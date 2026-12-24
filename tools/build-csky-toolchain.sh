#!/bin/bash
# Builds the csky-elf cross compiler for the DM-32 (HR_C7000, C-SKY CK803S) from GitHub copies of the sources.
# Everything goes in ~/tc (the sources in ~/tc/src, the compiler in ~/tc/csky-elf); then build the firmware with
#   make TC=$HOME/tc/csky-elf/bin/csky-elf-
# It needs (Debian / Ubuntu / WSL): sudo apt install build-essential git curl xz-utils m4 bison autoconf automake libtool
# About an hour on a laptop; it picks up where it stopped if it is run again.
set -ex
T=$HOME/tc; S=$T/src; P=$T/csky-elf; H=$T/host
export PATH=$P/bin:$H/bin:$PATH MAKEINFO=true
J=${J:-2}
mkdir -p $S $P $H
cd $S
# 1.4: the sources that are not git clones are fetched when missing (the script stopped here before: no ~/tc/src,
# no flex tarball, no GMP / MPFR / MPC)
[ -e flex-2.6.4.tar.gz ] || curl -fL --retry 3 -o flex-2.6.4.tar.gz https://github.com/westes/flex/releases/download/v2.6.4/flex-2.6.4.tar.gz
src() { [ -d $1 ] || { f=${2##*/}; [ -e $f ] || curl -fL --retry 3 -o $f $2; mkdir -p $1 && tar xf $f -C $1 --strip-components=1; }; }
src GMP https://ftp.gnu.org/gnu/gmp/gmp-6.3.0.tar.xz
src mpfr https://ftp.gnu.org/gnu/mpfr/mpfr-4.2.1.tar.xz
src mpc https://ftp.gnu.org/gnu/mpc/mpc-1.3.1.tar.gz
# flex (binutils from git needs it), from flex's own release tarball
if [ ! -x $H/bin/flex ]; then
  rm -rf flex-2.6.4 && tar xf flex-2.6.4.tar.gz && cd flex-2.6.4
  ./configure --prefix=$H --disable-nls >/dev/null && make -j$J >/dev/null && make install >/dev/null; cd $S
fi
# math libraries for GCC, built in its tree
for d in mpfr mpc; do [ -f $d/configure ] || (cd $d && autoreconf -fi >/dev/null 2>&1 || autoreconf -fi); done
[ -d gcc ] || git clone -q --depth 1 -b releases/gcc-14.2.0 https://github.com/gcc-mirror/gcc gcc
rm -f gcc/gmp gcc/mpfr gcc/mpc
for d in GMP mpfr mpc; do
  case $d in GMP) lib=libgmp.a;; mpfr) lib=libmpfr.a;; mpc) lib=libmpc.a;; esac
  # sweep app: guard each library by its own artifact, so one missing file does not rebuild the three
  [ -f $H/lib/$lib ] && continue
  mkdir -p b-$d && cd b-$d
  case $d in GMP) ../$d/configure --prefix=$H --disable-shared --enable-static >/dev/null;;
             *) ../$d/configure --prefix=$H --disable-shared --enable-static --with-gmp=$H --with-mpfr=$H >/dev/null;; esac
  make -j$J MAKEINFO=true >/dev/null && make install MAKEINFO=true >/dev/null; cd $S
done
[ -d binutils ] || git clone -q --depth 1 -b binutils-2_45-branch https://github.com/c-sky/binutils-gdb binutils
[ -d newlib ] || git clone -q --depth 1 -b newlib-4.4.0 https://github.com/mirror/newlib-cygwin newlib
# binutils
if [ ! -x $P/bin/csky-elf-as ]; then
  mkdir -p b-binutils && cd b-binutils
  ../binutils/configure --target=csky-elf --prefix=$P --disable-nls --disable-werror --disable-gdb --disable-gdbserver \
    --disable-sim --disable-gprofng --disable-readline --disable-libdecnumber --without-zstd
  make -j$J MAKEINFO=true && make install-strip MAKEINFO=true; cd $S
fi
# gcc (C only) and libgcc
if [ ! -x $P/bin/csky-elf-gcc ]; then
  mkdir -p b-gcc && cd b-gcc
  ../gcc/configure --target=csky-elf --prefix=$P --enable-languages=c --with-cpu=ck803s --with-float=soft \
    --disable-multilib --without-headers --with-newlib --disable-nls --disable-shared --disable-threads \
    --disable-libssp --disable-libquadmath --disable-libgomp --disable-libatomic --disable-bootstrap \
    --with-gmp=$H --with-mpfr=$H --with-mpc=$H
  make -j$J MAKEINFO=true all-gcc all-target-libgcc && make MAKEINFO=true install-strip-gcc install-target-libgcc; cd $S
fi
# newlib (nano)
if [ ! -f $P/csky-elf/lib/libc.a ]; then
  mkdir -p b-newlib && cd b-newlib
  ../newlib/configure --target=csky-elf --prefix=$P --disable-multilib --enable-newlib-nano-malloc \
    --disable-newlib-supplied-syscalls --enable-newlib-reent-small --disable-nls --disable-libgloss \
    CFLAGS_FOR_TARGET="-mcpu=ck803s -O2 -g -Wno-error=implicit-function-declaration"
  make -j$J MAKEINFO=true all-target-newlib && make MAKEINFO=true install-target-newlib; cd $S
fi
csky-elf-gcc --version | head -1
echo TOOLCHAIN_DONE
