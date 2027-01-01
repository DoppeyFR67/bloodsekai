// The Mac's side: a screen that exists only in software, pictures of it (ScreenCaptureKit), squeezed by the video chip (VideoToolbox, HEVC), and mouse and keys that come back.
// The encoder runs WITHOUT Apple's "low latency rate control": with it the M6 makes 63 pictures a second in 4K, without it about 200, and each one is not later.
#import <Cocoa/Cocoa.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#import <VideoToolbox/VideoToolbox.h>
#import <QuartzCore/QuartzCore.h>
#import <pthread.h>
#import <stdatomic.h>
#include <dlfcn.h>
#include "far.h"
#if !__has_feature(objc_arc)
#error build me with -fobjc-arc
#endif

// Private classes of CoreGraphics (the same ones virtual-monitor uses).
@interface CGVirtualDisplayDescriptor : NSObject
@property(retain) NSString *name; @property(retain) dispatch_queue_t queue; @property CGSize sizeInMillimeters; @property unsigned maxPixelsWide, maxPixelsHigh, vendorID, productID, serialNum;
@end
@interface CGVirtualDisplayMode : NSObject
- (instancetype)initWithWidth:(unsigned)w height:(unsigned)h refreshRate:(double)r;
@end
@interface CGVirtualDisplaySettings : NSObject
@property unsigned hiDPI; @property(retain) NSArray *modes;
@end
@interface CGVirtualDisplay : NSObject
- (instancetype)initWithDescriptor:(CGVirtualDisplayDescriptor *)d; - (BOOL)applySettings:(CGVirtualDisplaySettings *)s; @property(readonly) unsigned displayID;
@end

// Started by Bloodsekai.app: when that is gone, so are we.
__attribute__((constructor)) static void with_parent(void) { if (!getenv("BLOODSEKAI_CHILD")) return; static dispatch_source_t s; pid_t p = getppid(); s = dispatch_source_create(DISPATCH_SOURCE_TYPE_PROC, p, DISPATCH_PROC_EXIT, dispatch_get_global_queue(0, 0)); dispatch_source_set_event_handler(s, ^{ _exit(0); }); dispatch_resume(s); if (getppid() != p) _exit(0); }
uint64_t far_now(void) { return (uint64_t)(CACurrentMediaTime() * 1e6); }
int32_t far_allowed(void) { return (CGPreflightScreenCaptureAccess() ? 1 : 0) | (CGPreflightPostEventAccess() ? 2 : 0); }
int32_t far_ask(void) { if (!CGPreflightScreenCaptureAccess()) CGRequestScreenCaptureAccess(); if (!CGPreflightPostEventAccess()) CGRequestPostEventAccess(); return far_allowed(); }

// ---- the screen
static CGVirtualDisplay *plugged; static uint32_t screen, target, own_w, own_h, own_hz;   // ours if there is one; the one being shown
uint32_t far_plug(uint32_t wide, uint32_t high, uint32_t hz) { @autoreleasepool {
    CGVirtualDisplayDescriptor *d = [NSClassFromString(@"CGVirtualDisplayDescriptor") new]; if (!d) return 0;
    d.name = @"Far Screen"; d.queue = dispatch_queue_create("far.screen", 0); d.sizeInMillimeters = CGSizeMake(600, 340); d.maxPixelsWide = wide; d.maxPixelsHigh = high; d.vendorID = 0x4653; d.productID = 1; d.serialNum = 1;
    plugged = [[NSClassFromString(@"CGVirtualDisplay") alloc] initWithDescriptor:d]; CGVirtualDisplaySettings *s = [NSClassFromString(@"CGVirtualDisplaySettings") new]; s.hiDPI = 1;
    s.modes = @[ [[NSClassFromString(@"CGVirtualDisplayMode") alloc] initWithWidth:wide / 2 height:high / 2 refreshRate:hz] ]; if (!plugged || ![plugged applySettings:s]) { plugged = nil; return 0; }
    own_w = wide; own_h = high; own_hz = hz; screen = plugged.displayID; for (int i = 0; i < 40 && !CGDisplayIsActive(screen); i++) usleep(50000); usleep(300000);
    return screen; } }
void far_unplug(void) { @autoreleasepool { plugged = nil; screen = 0; } }

// ---- what waits to be sent
typedef struct Item { struct Item *next; FarPacket p; uint8_t *data; } Item;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t more = PTHREAD_COND_INITIALIZER; static Item *first, *last; static int over = 1;
static void put(FarPacket p, uint8_t *data) { Item *i = calloc(1, sizeof *i); i->p = p; i->data = data; pthread_mutex_lock(&lock); if (over) { free(data); free(i); } else { if (last) last->next = i; else first = i; last = i; pthread_cond_signal(&more); } pthread_mutex_unlock(&lock); }
int32_t far_next(uint8_t *out, size_t n, FarPacket *p, uint32_t wait_ms) {
    struct timespec t = { wait_ms / 1000, (wait_ms % 1000) * 1000000L }; memset(p, 0, sizeof *p); pthread_mutex_lock(&lock);
    if (!first && !over) pthread_cond_timedwait_relative_np(&more, &lock, &t); if (over) { pthread_mutex_unlock(&lock); return -1; }
    Item *i = first; if (i) { first = i->next; if (!first) last = NULL; } pthread_mutex_unlock(&lock); if (!i) return 0;
    *p = i->p; int fits = p->size <= n; if (fits && p->size) memcpy(out, i->data, p->size); free(i->data); free(i); return fits ? 1 : 0;
}
void far_pong(uint64_t at) { put((FarPacket){ .kind = FAR_PONG, .at = at }, NULL); }

// ---- pictures. Everything here happens on the queue `work`.
#define CHIP 2        // pictures in the video chip at once: with one it rests half of the time, with three they only wait longer (measured: 203 fps with two, 180 with three)
#define ROAD 24       // pictures under way to the other side at most
#define OLD 30000     // and none of them older than this, in microseconds
static dispatch_queue_t work; static VTCompressionSessionRef chip; static SCStream *stream; static dispatch_source_t beat, look; static CVPixelBufferRef now_; static uint64_t now_at, changed; static int busy, owed, polish, fresh; static uint32_t seq, shown;
// (The chip does not keep to the average it is told: 80 Mbit asked, 194 came with everything moving. Its hard limit makes it a third slower, and asking for less changes nothing then. What does help is `full`.)
static uint64_t left[256];   // when each picture went out
/// Is the road full? Two pictures may always be under way; more only while the oldest of them is young. So a slow network gives fewer pictures, not late ones.
static int full(void) { uint32_t n = seq - shown; return n >= ROAD || (n >= 2 && far_now() - left[(shown + 1) % 256] > OLD); }
static void squeeze(void) {
    if (!now_ || !chip) return; if (busy >= CHIP || full()) { owed = 1; return; }
    owed = 0; busy++; int key = fresh; fresh = 0; uint32_t n = ++seq; left[n % 256] = far_now(); uint64_t at = now_at; static int64_t tick; NSDictionary *o = key ? @{ (id)kVTEncodeFrameOptionKey_ForceKeyFrame : @YES } : nil;
    OSStatus r = VTCompressionSessionEncodeFrameWithOutputHandler(chip, now_, CMTimeMake(++tick, 240), kCMTimeInvalid, (__bridge CFDictionaryRef)o, NULL, ^(OSStatus st, VTEncodeInfoFlags f, CMSampleBufferRef b) {
        CMBlockBufferRef bb = b && !st ? CMSampleBufferGetDataBuffer(b) : NULL; size_t len = bb ? CMBlockBufferGetDataLength(bb) : 0;
        if (len) {   // The chip writes the length before each piece; decoders on the other side want start codes, and before a key picture what describes the stream.
            CMFormatDescriptionRef d = CMSampleBufferGetFormatDescription(b); size_t sets = 0, extra = 0; NSArray *a = (__bridge NSArray *)CMSampleBufferGetSampleAttachmentsArray(b, false); int real = !(a.count && [a[0][(id)kCMSampleAttachmentKey_NotSync] boolValue]);
            if (real) CMVideoFormatDescriptionGetHEVCParameterSetAtIndex(d, 0, NULL, NULL, &sets, NULL); for (size_t i = 0; i < sets; i++) { const uint8_t *s; size_t m; if (!CMVideoFormatDescriptionGetHEVCParameterSetAtIndex(d, i, &s, &m, NULL, NULL)) extra += m + 4; }
            uint8_t *q = malloc(len + extra), *w = q; for (size_t i = 0; i < sets; i++) { const uint8_t *s; size_t m; if (!CMVideoFormatDescriptionGetHEVCParameterSetAtIndex(d, i, &s, &m, NULL, NULL)) { memcpy(w, "\0\0\0\1", 4); memcpy(w + 4, s, m); w += m + 4; } }
            CMBlockBufferCopyDataBytes(bb, 0, len, w); for (size_t i = 0; i + 4 <= len;) { uint32_t m = (uint32_t)w[i] << 24 | w[i + 1] << 16 | w[i + 2] << 8 | w[i + 3]; memcpy(w + i, "\0\0\0\1", 4); i += 4 + (size_t)m; }
            put((FarPacket){ .kind = FAR_FRAME, .key = real, .seq = n, .size = (uint32_t)(len + extra), .at = at }, q);
        }
        dispatch_async(work, ^{ busy--; if (!len) { fresh = 1; owed = 1; if ((int32_t)(n - shown) > 0) shown++; } if (owed) squeeze(); });
    });
    if (r) { busy--; fresh = 1; owed = 1; }
}
@interface FarOut : NSObject <SCStreamOutput, SCStreamDelegate>
@end
@implementation FarOut
- (void)stream:(SCStream *)s didOutputSampleBuffer:(CMSampleBufferRef)b ofType:(SCStreamOutputType)t {
    CVPixelBufferRef p = CMSampleBufferGetImageBuffer(b); if (!p || s != stream) return; CVPixelBufferRetain(p); CVPixelBufferRelease(now_); now_ = p; now_at = changed = far_now(); polish = 2; squeeze();
}
- (void)stream:(SCStream *)s didStopWithError:(NSError *)e {   // (the screen was pulled out, for example: then the main one goes on)
    fprintf(stderr, "bloodsekai: the capture ended: %s\n", e.localizedDescription.UTF8String);
    dispatch_async(work, ^{ if (s != stream) return; uint32_t was = target; dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{ usleep(500000); if (was == CGMainDisplayID() || !far_choose(CGMainDisplayID())) far_stop(); }); });
}
@end
static FarOut *taker; static uint32_t cap_w, cap_h, bits; static _Atomic uint32_t vid_w;

// The pointer is drawn by the other side, so it never lags behind the hand. It only has to know what it looks like.
static void watch_pointer(void) { @autoreleasepool {
    static uint64_t was; static int turn; NSCursor *c = [NSCursor currentSystemCursor]; if (!c || c.image.size.width < 1) return; NSSize z = c.image.size; double across = CGDisplayBounds(target ? target : CGMainDisplayID()).size.width, k = across > 0 && vid_w ? vid_w / across : 2; /* pixels of the picture for one point of the screen: usually 2 */ int w = MAX(1, MIN(256, (int)ceil(z.width * k))), h = MAX(1, MIN(256, (int)ceil(z.height * k))); size_t n = (size_t)w * h * 4; uint8_t *q = calloc(1, n);
    CGColorSpaceRef rgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB); CGContextRef g = CGBitmapContextCreate(q, w, h, 8, w * 4, rgb, (CGBitmapInfo)kCGImageAlphaPremultipliedLast); CGColorSpaceRelease(rgb); NSRect r = NSMakeRect(0, 0, w, h); CGImageRef im = [c.image CGImageForProposedRect:&r context:nil hints:nil]; if (g && im) CGContextDrawImage(g, CGRectMake(0, 0, w, h), im); CGContextRelease(g);
    uint64_t sum = 1469598103934665603ull ^ (uint64_t)(w * 4096 + h); for (size_t i = 0; i < n; i++) sum = (sum ^ q[i]) * 1099511628211ull; if (sum == was && turn++ % 300) { free(q); return; } was = sum;
    put((FarPacket){ .kind = FAR_CURSOR, .size = (uint32_t)n, .width = w, .height = h, .hot_x = (int)(c.hotSpot.x * k), .hot_y = (int)(c.hotSpot.y * k) }, q); } }

/// The Mac's screens from left to right. Every one: number, width, height, Hz, marks (1 the main one, 2 ours), then its name with one byte before it that says how long.
static int listed(CGDirectDisplayID *id) { uint32_t n = 0; if (CGGetActiveDisplayList(12, id, &n)) return 0; for (uint32_t i = 1; i < n; i++) for (uint32_t j = i; j && CGDisplayBounds(id[j]).origin.x < CGDisplayBounds(id[j - 1]).origin.x; j--) { uint32_t t = id[j]; id[j] = id[j - 1]; id[j - 1] = t; } return (int)n; }
static void pixels(uint32_t id, uint32_t *w, uint32_t *h, uint32_t *hz) { CGDisplayModeRef m = CGDisplayCopyDisplayMode(id); *w = m ? (uint32_t)CGDisplayModeGetPixelWidth(m) : 0; *h = m ? (uint32_t)CGDisplayModeGetPixelHeight(m) : 0; *hz = m ? (uint32_t)lround(CGDisplayModeGetRefreshRate(m)) : 0; if (!*hz) *hz = 60; if (m) CGDisplayModeRelease(m); if (screen && id == screen) { *w = own_w; *h = own_h; *hz = own_hz; } /* (macOS does not know that yet about a screen that has only just come) */ }
static NSData *screens(void) {
    static CFDictionaryRef (*info)(uint32_t); static dispatch_once_t o; dispatch_once(&o, ^{ void *h = dlopen("/System/Library/Frameworks/CoreDisplay.framework/CoreDisplay", RTLD_LAZY); if (h) info = (CFDictionaryRef(*)(uint32_t))dlsym(h, "CoreDisplay_DisplayCreateInfoDictionary"); });
    CGDirectDisplayID id[12]; int n = listed(id); NSMutableData *d = [NSMutableData data];
    for (int i = 0; i < n; i++) {
        uint32_t v[5] = { id[i] }; pixels(id[i], &v[1], &v[2], &v[3]); v[4] = (id[i] == CGMainDisplayID() ? 1 : 0) | (screen && id[i] == screen ? 2 : 0); NSDictionary *x = info ? (__bridge_transfer NSDictionary *)info(id[i]) : nil, *names = x[@"DisplayProductName"];
        NSString *s = screen && id[i] == screen ? @"Extra screen" : [names isKindOfClass:NSDictionary.class] ? names[@"en_US"] ?: names.allValues.firstObject : nil; if (!s.length) s = [NSString stringWithFormat:@"Screen %d", i + 1]; if (s.length > 40) s = [s substringToIndex:40];
        NSData *t = [s dataUsingEncoding:NSUTF8StringEncoding]; uint8_t k = (uint8_t)MIN(255, t.length); [d appendBytes:v length:sizeof v]; [d appendBytes:&k length:1]; [d appendBytes:t.bytes length:k];
    } return d; }
/// Tells the other side, if something is different from the last time.
static void tell_screens(int always) { @autoreleasepool { static NSData *was; @synchronized(NSProcessInfo.processInfo) { NSData *d = screens(); if (!always && [d isEqual:was]) return; was = d; uint8_t *q = malloc(d.length + 1); memcpy(q, d.bytes, d.length); put((FarPacket){ .kind = FAR_SCREENS, .size = (uint32_t)d.length }, q); } } }

static SCDisplay *seen(uint32_t id) { __block SCDisplay *d = nil; dispatch_semaphore_t done = dispatch_semaphore_create(0); [SCShareableContent getShareableContentWithCompletionHandler:^(SCShareableContent *x, NSError *e) { for (SCDisplay *y in x.displays) if (y.displayID == id) d = y; if (!d) fprintf(stderr, "bloodsekai: cannot see screen %u: %s\n", id, e.localizedDescription.UTF8String ?: "it is not in macOS's list"); dispatch_semaphore_signal(done); }]; dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC)); return d; }
static void no_pictures(void) { if (stream) [stream stopCaptureWithCompletionHandler:nil]; stream = nil; if (chip) { VTCompressionSessionCompleteFrames(chip, kCMTimeInvalid); VTCompressionSessionInvalidate(chip); CFRelease(chip); chip = NULL; } CVPixelBufferRelease(now_); now_ = NULL; }
/// From now on pictures of this screen. (What is under way of the last one still arrives, before the word that a new one begins.)
static int aim(uint32_t of) {
    SCDisplay *d = seen(of); if (!d) return 0; uint32_t w, h, hz; pixels(of, &w, &h, &hz); if (!w || !h) return 0; double k = fmin(1, fmin((double)cap_w / w, (double)cap_h / h)); w = (uint32_t)(w * k) & ~1u; h = (uint32_t)(h * k) & ~1u; VTCompressionSessionRef v = NULL;
    if (VTCompressionSessionCreate(NULL, w, h, kCMVideoCodecType_HEVC, (__bridge CFDictionaryRef)@{ (id)kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder : @YES }, NULL, NULL, NULL, NULL, &v)) return 0;
    NSDictionary *o = @{ (id)kVTCompressionPropertyKey_RealTime : @YES, (id)kVTCompressionPropertyKey_AllowFrameReordering : @NO, (id)kVTCompressionPropertyKey_ExpectedFrameRate : @240, (id)kVTCompressionPropertyKey_AverageBitRate : @((long)bits * 1000000), (id)kVTCompressionPropertyKey_PrioritizeEncodingSpeedOverQuality : @YES, (id)kVTCompressionPropertyKey_MaxKeyFrameInterval : @1000000,
        (id)kVTCompressionPropertyKey_ColorPrimaries : (id)kCVImageBufferColorPrimaries_ITU_R_709_2, (id)kVTCompressionPropertyKey_TransferFunction : (id)kCVImageBufferTransferFunction_ITU_R_709_2, (id)kVTCompressionPropertyKey_YCbCrMatrix : (id)kCVImageBufferYCbCrMatrix_ITU_R_709_2 };
    for (id q in o) VTSessionSetProperty(v, (__bridge CFStringRef)q, (__bridge CFTypeRef)o[q]);
    // Not weighing every spot of the picture by itself makes the chip about 6 % faster, with the same sharpness (44.5 dB for 44.9 in motion, 47.3 for 46.8 at rest). An older macOS may not know the word; then it stays as it was.
    VTSessionSetProperty(v, CFSTR("SpatialAdaptiveQPLevel"), (__bridge CFTypeRef)@0); VTCompressionSessionPrepareToEncodeFrames(v);
    SCStreamConfiguration *c = [SCStreamConfiguration new]; c.width = w; c.height = h; c.minimumFrameInterval = kCMTimeZero; c.queueDepth = 6; c.pixelFormat = kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange; c.colorMatrix = kCGDisplayStreamYCbCrMatrix_ITU_R_709_2; c.colorSpaceName = kCGColorSpaceSRGB; c.showsCursor = NO;
    SCStream *s = [[SCStream alloc] initWithFilter:[[SCContentFilter alloc] initWithDisplay:d excludingWindows:@[]] configuration:c delegate:taker]; [s addStreamOutput:taker type:SCStreamOutputTypeScreen sampleHandlerQueue:work error:nil];
    dispatch_sync(work, ^{ no_pictures(); chip = v; stream = s; target = of; vid_w = w; owed = polish = 0; fresh = 1; put((FarPacket){ .kind = FAR_SCREEN, .seq = of, .key = hz, .width = w, .height = h }, NULL); });
    __block int ok = 0; dispatch_semaphore_t done = dispatch_semaphore_create(0); [s startCaptureWithCompletionHandler:^(NSError *e) { if (e) fprintf(stderr, "bloodsekai: capture refused: %s\n", e.localizedDescription.UTF8String); ok = !e; dispatch_semaphore_signal(done); }];
    dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC)); return ok;
}
int32_t far_choose(uint32_t id) { @autoreleasepool { static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER; pthread_mutex_lock(&one); if (!id && !screen) { int small = cap_w == 3200 && cap_h == 1800; /* (smooth: the screen itself stays 4K) */ far_plug(small ? 3840 : cap_w, small ? 2160 : cap_h, 240); } if (!id) id = screen; __block int ok = 0; uint32_t of = id;
    // Never on the thread that called: a stream made on the main thread answers on the main thread, and that one is waiting here.
    dispatch_semaphore_t done = dispatch_semaphore_create(0); dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{ ok = of && aim(of); dispatch_semaphore_signal(done); }); dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER); tell_screens(1); pthread_mutex_unlock(&one); return ok; } }

/// Small pictures of all screens, so that one can see what is where. Not again while the last ones are still being made.
void far_shots(void) { @autoreleasepool {
    static atomic_int busy_; if (atomic_exchange(&busy_, 1)) return; [SCShareableContent getShareableContentWithCompletionHandler:^(SCShareableContent *x, NSError *e) {
        dispatch_group_t g = dispatch_group_create(); for (SCDisplay *d in x.displays) {
            uint32_t w, h, hz, id = d.displayID; pixels(id, &w, &h, &hz); if (!w || !h) continue; h = (uint32_t)(640.0 * h / w); w = 640; if (h > 1200) continue; SCStreamConfiguration *c = [SCStreamConfiguration new]; c.width = w; c.height = h; c.showsCursor = NO; c.colorSpaceName = kCGColorSpaceSRGB; dispatch_group_enter(g);
            [SCScreenshotManager captureImageWithFilter:[[SCContentFilter alloc] initWithDisplay:d excludingWindows:@[]] configuration:c completionHandler:^(CGImageRef im, NSError *e2) {
                if (im) { size_t n = (size_t)w * h * 4; uint8_t *q = calloc(1, n); CGColorSpaceRef rgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB); CGContextRef t = CGBitmapContextCreate(q, w, h, 8, w * 4, rgb, (CGBitmapInfo)kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little); CGColorSpaceRelease(rgb); if (t) CGContextDrawImage(t, CGRectMake(0, 0, w, h), im); CGContextRelease(t); put((FarPacket){ .kind = FAR_SHOT, .seq = id, .size = (uint32_t)n, .width = w, .height = h }, q); }
                dispatch_group_leave(g); }]; }
        dispatch_group_notify(g, dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{ atomic_store(&busy_, 0); }); }]; } }

int32_t far_start(uint32_t wide, uint32_t high, uint32_t mbit) { @autoreleasepool {
    if (!work) work = dispatch_queue_create("far.work", dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL, QOS_CLASS_USER_INTERACTIVE, 0)); cap_w = wide; cap_h = high; bits = mbit; if (!taker) taker = [FarOut new];
    dispatch_sync(work, ^{ seq = shown = 0; busy = owed = polish = 0; fresh = 1; }); pthread_mutex_lock(&lock); over = 0; pthread_mutex_unlock(&lock);
    CGDirectDisplayID any[12]; if (!far_choose(screen || !listed(any) ? 0 : CGMainDisplayID())) { far_stop(); return 0; }
    // macOS sends nothing while nothing changes: so what was left out for lack of room is made up for here, and a picture that has come to rest is sent twice more, which makes text sharp.
    beat = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, work); dispatch_source_set_timer(beat, DISPATCH_TIME_NOW, 20 * NSEC_PER_MSEC, 2 * NSEC_PER_MSEC); dispatch_source_set_event_handler(beat, ^{ if (owed || fresh) squeeze(); else if (polish && far_now() - changed > 150000) { polish--; squeeze(); } }); dispatch_resume(beat);
    look = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_queue_create("far.pointer", 0)); dispatch_source_set_timer(look, DISPATCH_TIME_NOW, 33 * NSEC_PER_MSEC, 5 * NSEC_PER_MSEC); __block int turn = 0; dispatch_source_set_event_handler(look, ^{ watch_pointer(); if (++turn % 30 == 0) tell_screens(0); }); dispatch_resume(look);
    return 1; } }
void far_stop(void) { @autoreleasepool {
    pthread_mutex_lock(&lock); over = 1; Item *i = first; first = last = NULL; pthread_cond_broadcast(&more); pthread_mutex_unlock(&lock); while (i) { Item *n = i->next; free(i->data); free(i); i = n; }
    if (!work) return; dispatch_async(work, ^{ no_pictures(); if (beat) dispatch_source_cancel(beat); if (look) dispatch_source_cancel(look); beat = look = nil; }); } }
void far_ack(uint32_t n) { if (work) dispatch_async(work, ^{ if ((int32_t)(n - shown) > 0 && (int32_t)(seq - n) >= 0) shown = n; if (owed) squeeze(); }); }
void far_want_key(void) { if (work) dispatch_async(work, ^{ fresh = 1; }); }

// ---- mouse and keys
static CGEventSourceRef hand(void) { static CGEventSourceRef s; static dispatch_once_t o; dispatch_once(&o, ^{ s = CGEventSourceCreate(kCGEventSourceStateHIDSystemState); }); return s; }
static CGPoint where;
void far_mouse(uint32_t type, float x, float y, uint32_t button, uint32_t clicks, uint64_t flags) {
    CGRect b = CGDisplayBounds(target ? target : CGMainDisplayID()); CGPoint p = { b.origin.x + fmin(fmax(x, 0), .99999) * b.size.width, b.origin.y + fmin(fmax(y, 0), .99999) * b.size.height };
    CGEventRef e = CGEventCreateMouseEvent(hand(), type, p, button > 2 ? kCGMouseButtonCenter : button); if (!e) return; CGEventSetIntegerValueField(e, kCGMouseEventDeltaX, lround(p.x - where.x)); CGEventSetIntegerValueField(e, kCGMouseEventDeltaY, lround(p.y - where.y)); CGEventSetIntegerValueField(e, kCGMouseEventButtonNumber, button); if (clicks) CGEventSetIntegerValueField(e, kCGMouseEventClickState, clicks);
    where = p; CGEventSetFlags(e, flags); CGEventPost(kCGHIDEventTap, e); CFRelease(e);
}
// Whole notches go out as a wheel sends them; finer steps (touchpads, free wheels) as smooth scrolling, which only the session tap keeps as it is.
void far_wheel(int32_t dx, int32_t dy, uint32_t smooth, uint64_t flags) { CGEventRef e = CGEventCreateScrollWheelEvent2(hand(), kCGScrollEventUnitPixel, 2, dy, -dx, 0); if (!e) return; CGEventSetLocation(e, where); if (smooth) CGEventSetIntegerValueField(e, kCGScrollWheelEventIsContinuous, 1); CGEventSetFlags(e, flags); CGEventPost(smooth ? kCGSessionEventTap : kCGHIDEventTap, e); CFRelease(e); }
void far_press(uint32_t code, uint32_t down, uint32_t repeat, uint64_t flags) { CGEventRef e = CGEventCreateKeyboardEvent(hand(), code, down); if (!e) return; if (repeat) CGEventSetIntegerValueField(e, kCGKeyboardEventAutorepeat, 1); CGEventSetFlags(e, flags); CGEventPost(kCGHIDEventTap, e); CFRelease(e); }
