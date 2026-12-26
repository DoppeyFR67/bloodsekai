// The Mac's side: a screen that exists only in software, pictures of it (ScreenCaptureKit), squeezed by the video chip (VideoToolbox, HEVC), and mouse and keys that come back.
// The encoder runs WITHOUT Apple's "low latency rate control": with it the M6 makes 63 pictures a second in 4K, without it about 200, and each one is not later.
#import <Cocoa/Cocoa.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#import <VideoToolbox/VideoToolbox.h>
#import <QuartzCore/QuartzCore.h>
#import <pthread.h>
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

uint64_t far_now(void) { return (uint64_t)(CACurrentMediaTime() * 1e6); }
int32_t far_allowed(void) { return (CGPreflightScreenCaptureAccess() ? 1 : 0) | (CGPreflightPostEventAccess() ? 2 : 0); }
int32_t far_ask(void) { if (!CGPreflightScreenCaptureAccess()) CGRequestScreenCaptureAccess(); if (!CGPreflightPostEventAccess()) CGRequestPostEventAccess(); return far_allowed(); }

// ---- the screen
static CGVirtualDisplay *plugged; static uint32_t screen;
uint32_t far_plug(uint32_t wide, uint32_t high, uint32_t hz) { @autoreleasepool {
    CGVirtualDisplayDescriptor *d = [NSClassFromString(@"CGVirtualDisplayDescriptor") new]; if (!d) return 0;
    d.name = @"Far Screen"; d.queue = dispatch_queue_create("far.screen", 0); d.sizeInMillimeters = CGSizeMake(600, 340); d.maxPixelsWide = wide; d.maxPixelsHigh = high; d.vendorID = 0x4653; d.productID = 1; d.serialNum = 1;
    uint32_t before = CGMainDisplayID(); plugged = [[NSClassFromString(@"CGVirtualDisplay") alloc] initWithDescriptor:d]; CGVirtualDisplaySettings *s = [NSClassFromString(@"CGVirtualDisplaySettings") new]; s.hiDPI = 1;
    s.modes = @[ [[NSClassFromString(@"CGVirtualDisplayMode") alloc] initWithWidth:wide / 2 height:high / 2 refreshRate:hz] ]; if (!plugged || ![plugged applySettings:s]) { plugged = nil; return 0; }
    screen = plugged.displayID; for (int i = 0; i < 40 && !CGDisplayIsActive(screen); i++) usleep(50000); usleep(300000);
    // The desktop as it is, with all its windows, goes on showing on the new screen: the old one becomes its mirror. When ours is unplugged everything is where it was.
    CGDisplayConfigRef c; if (before && before != screen && !CGBeginDisplayConfiguration(&c)) { CGConfigureDisplayMirrorOfDisplay(c, before, screen); if (CGCompleteDisplayConfiguration(c, kCGConfigureForAppOnly)) CGCancelDisplayConfiguration(c); usleep(500000); }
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
    CVPixelBufferRef p = CMSampleBufferGetImageBuffer(b); if (!p) return; CVPixelBufferRetain(p); CVPixelBufferRelease(now_); now_ = p; now_at = changed = far_now(); polish = 2; squeeze();
}
- (void)stream:(SCStream *)s didStopWithError:(NSError *)e { fprintf(stderr, "farscreen: the capture ended: %s\n", e.localizedDescription.UTF8String); far_stop(); }
@end
static FarOut *taker;

// The pointer is drawn by the other side, so it never lags behind the hand. It only has to know what it looks like.
static void watch_pointer(void) { @autoreleasepool {
    static uint64_t was; static int turn; NSCursor *c = [NSCursor currentSystemCursor]; if (!c || c.image.size.width < 1) return; NSSize z = c.image.size; int w = MIN(256, (int)ceil(z.width * 2)), h = MIN(256, (int)ceil(z.height * 2)); size_t n = (size_t)w * h * 4; uint8_t *q = calloc(1, n);
    CGColorSpaceRef rgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB); CGContextRef g = CGBitmapContextCreate(q, w, h, 8, w * 4, rgb, (CGBitmapInfo)kCGImageAlphaPremultipliedLast); CGColorSpaceRelease(rgb); NSRect r = NSMakeRect(0, 0, w, h); CGImageRef im = [c.image CGImageForProposedRect:&r context:nil hints:nil]; if (g && im) CGContextDrawImage(g, CGRectMake(0, 0, w, h), im); CGContextRelease(g);
    uint64_t sum = 1469598103934665603ull ^ (uint64_t)(w * 4096 + h); for (size_t i = 0; i < n; i++) sum = (sum ^ q[i]) * 1099511628211ull; if (sum == was && turn++ % 300) { free(q); return; } was = sum;
    put((FarPacket){ .kind = FAR_CURSOR, .size = (uint32_t)n, .width = w, .height = h, .hot_x = (int)(c.hotSpot.x * 2), .hot_y = (int)(c.hotSpot.y * 2) }, q); } }

int32_t far_start(uint32_t wide, uint32_t high, uint32_t mbit) { @autoreleasepool {
    if (!work) work = dispatch_queue_create("far.work", dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL, QOS_CLASS_USER_INTERACTIVE, 0)); uint32_t of = screen ? screen : CGMainDisplayID();
    pthread_mutex_lock(&lock); over = 0; pthread_mutex_unlock(&lock); __block VTCompressionSessionRef v = NULL;
    if (VTCompressionSessionCreate(NULL, wide, high, kCMVideoCodecType_HEVC, (__bridge CFDictionaryRef)@{ (id)kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder : @YES }, NULL, NULL, NULL, NULL, &v)) { far_stop(); return 0; }
    NSDictionary *o = @{ (id)kVTCompressionPropertyKey_RealTime : @YES, (id)kVTCompressionPropertyKey_AllowFrameReordering : @NO, (id)kVTCompressionPropertyKey_ExpectedFrameRate : @240, (id)kVTCompressionPropertyKey_AverageBitRate : @((long)mbit * 1000000), (id)kVTCompressionPropertyKey_PrioritizeEncodingSpeedOverQuality : @YES, (id)kVTCompressionPropertyKey_MaxKeyFrameInterval : @1000000,
        (id)kVTCompressionPropertyKey_ColorPrimaries : (id)kCVImageBufferColorPrimaries_ITU_R_709_2, (id)kVTCompressionPropertyKey_TransferFunction : (id)kCVImageBufferTransferFunction_ITU_R_709_2, (id)kVTCompressionPropertyKey_YCbCrMatrix : (id)kCVImageBufferYCbCrMatrix_ITU_R_709_2 };
    for (id k in o) VTSessionSetProperty(v, (__bridge CFStringRef)k, (__bridge CFTypeRef)o[k]); VTCompressionSessionPrepareToEncodeFrames(v);
    dispatch_sync(work, ^{ chip = v; seq = shown = 0; busy = owed = polish = 0; fresh = 1; }); taker = [FarOut new]; __block int32_t ok = 0; dispatch_semaphore_t done = dispatch_semaphore_create(0);
    [SCShareableContent getShareableContentWithCompletionHandler:^(SCShareableContent *x, NSError *e) {
        SCDisplay *d = nil; for (SCDisplay *y in x.displays) if (y.displayID == of) d = y; if (!d) { fprintf(stderr, "farscreen: cannot see the screen: %s\n", e.localizedDescription.UTF8String ?: "it is not in macOS's list"); dispatch_semaphore_signal(done); return; }
        SCStreamConfiguration *c = [SCStreamConfiguration new]; c.width = wide; c.height = high; c.minimumFrameInterval = kCMTimeZero; c.queueDepth = 6; c.pixelFormat = kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange; c.colorMatrix = kCGDisplayStreamYCbCrMatrix_ITU_R_709_2; c.colorSpaceName = kCGColorSpaceSRGB; c.showsCursor = NO;
        SCStream *s = [[SCStream alloc] initWithFilter:[[SCContentFilter alloc] initWithDisplay:d excludingWindows:@[]] configuration:c delegate:taker]; [s addStreamOutput:taker type:SCStreamOutputTypeScreen sampleHandlerQueue:work error:nil];
        [s startCaptureWithCompletionHandler:^(NSError *e2) { if (e2) fprintf(stderr, "farscreen: capture refused: %s\n", e2.localizedDescription.UTF8String); else { stream = s; ok = 1; } dispatch_semaphore_signal(done); }]; }];
    dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC)); if (!ok) { far_stop(); return 0; }
    // macOS sends nothing while nothing changes: so what was left out for lack of room is made up for here, and a picture that has come to rest is sent twice more, which makes text sharp.
    beat = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, work); dispatch_source_set_timer(beat, DISPATCH_TIME_NOW, 20 * NSEC_PER_MSEC, 2 * NSEC_PER_MSEC); dispatch_source_set_event_handler(beat, ^{ if (owed || fresh) squeeze(); else if (polish && far_now() - changed > 150000) { polish--; squeeze(); } }); dispatch_resume(beat);
    look = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_queue_create("far.pointer", 0)); dispatch_source_set_timer(look, DISPATCH_TIME_NOW, 33 * NSEC_PER_MSEC, 5 * NSEC_PER_MSEC); dispatch_source_set_event_handler(look, ^{ watch_pointer(); }); dispatch_resume(look);
    return 1; } }
void far_stop(void) { @autoreleasepool {
    pthread_mutex_lock(&lock); over = 1; Item *i = first; first = last = NULL; pthread_cond_broadcast(&more); pthread_mutex_unlock(&lock); while (i) { Item *n = i->next; free(i->data); free(i); i = n; }
    if (!work) return; dispatch_async(work, ^{ if (stream) [stream stopCaptureWithCompletionHandler:nil]; stream = nil; if (beat) dispatch_source_cancel(beat); if (look) dispatch_source_cancel(look); beat = look = nil; if (chip) { VTCompressionSessionInvalidate(chip); CFRelease(chip); chip = NULL; } CVPixelBufferRelease(now_); now_ = NULL; }); } }
void far_ack(uint32_t n) { if (work) dispatch_async(work, ^{ if ((int32_t)(n - shown) > 0 && (int32_t)(seq - n) >= 0) shown = n; if (owed) squeeze(); }); }
void far_want_key(void) { if (work) dispatch_async(work, ^{ fresh = 1; }); }

// ---- mouse and keys
static CGEventSourceRef hand(void) { static CGEventSourceRef s; static dispatch_once_t o; dispatch_once(&o, ^{ s = CGEventSourceCreate(kCGEventSourceStateHIDSystemState); }); return s; }
static CGPoint where;
void far_mouse(uint32_t type, float x, float y, uint32_t button, uint32_t clicks, uint64_t flags) {
    CGRect b = CGDisplayBounds(screen ? screen : CGMainDisplayID()); CGPoint p = { b.origin.x + fmin(fmax(x, 0), .99999) * b.size.width, b.origin.y + fmin(fmax(y, 0), .99999) * b.size.height };
    CGEventRef e = CGEventCreateMouseEvent(hand(), type, p, button > 2 ? kCGMouseButtonCenter : button); if (!e) return; CGEventSetIntegerValueField(e, kCGMouseEventDeltaX, lround(p.x - where.x)); CGEventSetIntegerValueField(e, kCGMouseEventDeltaY, lround(p.y - where.y)); CGEventSetIntegerValueField(e, kCGMouseEventButtonNumber, button); if (clicks) CGEventSetIntegerValueField(e, kCGMouseEventClickState, clicks);
    where = p; CGEventSetFlags(e, flags); CGEventPost(kCGHIDEventTap, e); CFRelease(e);
}
// Whole notches go out as a wheel sends them; finer steps (touchpads, free wheels) as smooth scrolling, which only the session tap keeps as it is.
void far_wheel(int32_t dx, int32_t dy, uint32_t smooth, uint64_t flags) { CGEventRef e = CGEventCreateScrollWheelEvent2(hand(), kCGScrollEventUnitPixel, 2, dy, -dx, 0); if (!e) return; CGEventSetLocation(e, where); if (smooth) CGEventSetIntegerValueField(e, kCGScrollWheelEventIsContinuous, 1); CGEventSetFlags(e, flags); CGEventPost(smooth ? kCGSessionEventTap : kCGHIDEventTap, e); CFRelease(e); }
void far_press(uint32_t code, uint32_t down, uint32_t repeat, uint64_t flags) { CGEventRef e = CGEventCreateKeyboardEvent(hand(), code, down); if (!e) return; if (repeat) CGEventSetIntegerValueField(e, kCGKeyboardEventAutorepeat, 1); CGEventSetFlags(e, flags); CGEventPost(kCGHIDEventTap, e); CFRelease(e); }
