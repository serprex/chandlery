PATH=/llvm/bin:$PATH
cd /test
clang --version | sed 1q
clang -O2 -c a.c && clang -O2 -c b.c && clang a.o b.o -o a && ./a x
clang -g a.c b.c -o a && ./a
clang++ -O2 -fno-exceptions p.cc -o p && ./p
clang++ -O2 -fwasm-exceptions p.cc -lunwind -o p && ./p
llvm-ar rcs libb.a b.o && llvm-nm libb.a && clang a.o -L. -lb -o a && ./a
echo 'int main(){return 0' | clang -xc - || echo "clang gave $?"
echo 'int no(); int main(){return no();}' | clang -xc - 2>/dev/null || echo "clang gave $?"
echo 'X' | clang -DX=1 -E -P -
clang cwd.c -o cwd && ./cwd
