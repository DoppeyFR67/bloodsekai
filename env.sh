# source env.sh   puts the pinned Blood (0.0.23) on the path, if it is unpacked where BLOODSEKAI_BLOOD says; otherwise the one already on the path is used
d="${BLOODSEKAI_BLOOD:-/Volumes/Seagate/Applications/Blood}"
if [ -d "$d/bin" ]; then export PATH="$d/bin:$PATH" BLOOD_CACHE_DIR="$d/cache"; fi
