set -euo pipefail
mkdir -p build
head -n 154 kit/extern/musl/src/crypt/crypt_sha256.c > build/digest.h
kit="$PWD/kit"
mb="$kit/build/cpp"
sr="$mb/guest-sysroot"
echo '#define MINIZ_EXPORT' > build/miniz_export.h
/usr/bin/python3 package.py font
/usr/bin/python3 sequences.py
# Use miniBox clocks and process metadata, excluding host TSC calibration.
sed -n '1,14p;16,87p;177,198p;208,229p;272,329p' upstream/src/runtime_kernel.c > build/keys.c
echo 'static uint64_t read_tsc(void){return process_time_counter();}
static uint64_t tsc_frequency(void){return 1000000000;}' >> build/keys.c
sed -n '111,165p' upstream/src/runtime_kernel.c >> build/keys.c
echo 'static const RuntimeExport exports[]={' >> build/keys.c
sed -n '332,342p;347,349p;352,353p;/{"scePthreadOnce"/,$p' upstream/src/runtime_kernel.c >> build/keys.c
sed -n '1,167p;182,206p;213,258p;264,390p;457,466p;487,493p' upstream/src/runtime_extra.c > build/extra.c
echo 'static const RuntimeExport exports[]={' >> build/extra.c
sed -n '533p;571,584p;587,588p;590,630p;633,650p' upstream/src/runtime_extra.c >> build/extra.c
echo '}; uintptr_t runtime_extra_resolve(const char *key){return RUNTIME_LOOKUP(exports,key);}' >> build/extra.c
# miniBox provides pthread stacks and TLS. Avoid desktop-specific thread setup.
sed -e '/asm\/prctl.h/d' -e '/syscall(SYS_arch_prctl/c\    extern void set_game_tcb(void *); set_game_tcb(base);' \
    -e '/pthread_setname_np/d' -e 's/void \*stack_memory=runtime_low_map(.*);/void *stack_memory=NULL;/' \
    upstream/src/runtime_thread.c > build/thread.c
sed -n '1,8p;10,223p;235,302p;332p;389,391p;480,586p;599,650p;691,709p;711,715p;717,719p;751,755p;761,762p;764,765p;768,776p;779p' upstream/src/runtime_services.c > build/services.c
sed -n '17,21p;244,255p' upstream/src/runtime_webapi.c > build/webapi.inc
echo 'static int32_t offline_web(void){return WEBAPI_NOT_SIGNED_IN;}' >> build/webapi.inc
sed -i '/^static const RuntimeExport exports/i #include "webapi.inc"' build/services.c
echo '{"sceNpWebApiInitialize",lib_init_id},{"sceNpWebApiTerminate",ok_void},
{"sceNpWebApiCreateContext",offline_web},{"sceNpWebApiCreateContextA",offline_web},
{"sceNpWebApiDeleteContext",ok_void},{"sceNpWebApiAbortRequest",ok_void},
{"sceNpWebApiGetMemoryPoolStats",webapi_pool_stats},{"sceNpWebApiUtilityParseNpId",webapi_parse_npid},
{"sceSaveDataDialogInitialize",save_init},{"sceSaveDataDialogTerminate",save_term},
}; int runtime_pad_second_user(void){return 0;}
uintptr_t runtime_services_resolve(const char *key){return RUNTIME_LOOKUP(exports,key);}' >> build/services.c
sed -n '46,57p' upstream/src/runtime_file.c > build/stat-layout.h
sed -n '532,545p' upstream/src/runtime_file.c > build/file-abi.h
sed -n '563,571p' upstream/src/runtime_file.c > build/file-exports.h
sed -n '44,68p' upstream/src/runtime_pad.c > build/pad-layout.h
for file in build/{services,keys,extra,thread}.c upstream/src/runtime_{mutex,rwlock,sema,content,json,rtc}.c; do
  gcc -O2 -Iupstream/src -specs "$sr/lib/musl-gcc.specs" -fvisibility=hidden -mcmodel=large \
    -fcf-protection=none -fno-stack-protector -fno-pic -fno-pie -DCHIMERA_GUEST \
    -finstrument-functions -Ibuild -c "$file" -o "build/trace-$(basename "$file").o"
done
gcc -O2 -Iupstream/src -specs "$sr/lib/musl-gcc.specs" -fvisibility=hidden -mcmodel=large \
  -fcf-protection=none -fno-stack-protector -fno-pic -fno-pie -DCHIMERA_GUEST \
  -Ikit/extern/emulibc -Ikit/source/guest/include -Ikit/extern/jsmn -Ibuild -Iminiz \
  -DMINIZ_NO_TIME -DMINIZ_NO_STDIO -DMINIZ_NO_ARCHIVE_WRITING_APIS -DMINIZ_NO_ZLIB_COMPATIBLE_NAMES \
  guest.c build/trace-*.o miniz/miniz{,_zip,_tinfl,_tdef}.c -static -no-pie \
  -Wl,-Ttext-segment=0x1000000000,--eh-frame-hdr,-O2,--no-relax,-z,stack-size=8388608 \
  -T "$kit/source/guest/linkscript.T" "$mb/source/guest/"{cxxglue,emulibc}.c.o \
  -L"$sr/lib" -Wl,-u,pthread_once,-u,pthread_cond_wait,-u,pthread_cond_broadcast,-u,pthread_key_create \
  -lstdc++ -lgcc -lgcc_eh -lc -o build/core.wbx
/usr/bin/python3 package.py












