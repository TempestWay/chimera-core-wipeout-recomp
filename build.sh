set -euo pipefail
mkdir -p build
head -n 154 kit/extern/musl/src/crypt/crypt_sha256.c > build/digest.h
kit="$PWD/kit"
mb="$kit/build/cpp"
sr="$mb/guest-sysroot"
echo '#define MINIZ_EXPORT' > build/miniz_export.h
/usr/bin/python3 package.py font
# Only take the kernel key and once APIs. Host clocks and signals are excluded.
sed -n '1,14p;16,42p;272,329p' upstream/src/runtime_kernel.c > build/keys.c
echo 'static const RuntimeExport exports[]={' >> build/keys.c
sed -n '/{"scePthreadOnce"/,$p' upstream/src/runtime_kernel.c >> build/keys.c
gcc -O2 -Iupstream/src -specs "$sr/lib/musl-gcc.specs" -fvisibility=hidden -mcmodel=large \
  -fcf-protection=none -fno-stack-protector -fno-pic -fno-pie -DCHIMERA_GUEST \
  -Ikit/extern/emulibc -Ikit/source/guest/include -Ikit/extern/jsmn -Ibuild -Iminiz \
  -DMINIZ_NO_TIME -DMINIZ_NO_STDIO -DMINIZ_NO_ARCHIVE_WRITING_APIS -DMINIZ_NO_ZLIB_COMPATIBLE_NAMES \
  guest.c build/keys.c upstream/src/runtime_{mutex,rwlock,sema,content}.c miniz/miniz{,_zip,_tinfl,_tdef}.c -static -no-pie \
  -Wl,--eh-frame-hdr,-O2,--no-relax,-z,stack-size=8388608 \
  -T "$kit/source/guest/linkscript.T" "$mb/source/guest/"{cxxglue,emulibc}.c.o \
  -L"$sr/lib" -Wl,-u,pthread_once,-u,pthread_cond_wait,-u,pthread_cond_broadcast,-u,pthread_key_create \
  -lstdc++ -lgcc -lgcc_eh -lc -o build/core.wbx
/usr/bin/python3 package.py



