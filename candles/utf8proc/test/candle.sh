# upstream's tests that need no files of Unicode's, & two of those that do: normalization & graphemes
source="$source
https://www.unicode.org/Public/18.0.0/ucd/NormalizationTest.txt 25a50d816764b04abfb4a646d3eb2b2a803284c3873d9a06757b94fe4513dde3
https://www.unicode.org/Public/18.0.0/ucd/auxiliary/GraphemeBreakTest.txt b0cf047ee94485bbdc846de2b902f5f8a815f6b674f9d04223cddadd91c9df31"
tools="$tools posix-xsi"
build() {
	cd ../utf8proc-$version
	c17 -c test/tests.c
	for t in case custom iterate valid charwidth misc maxdecomposition normtest graphemetest; do
		c17 -D _XOPEN_SOURCE=800 -D 'UNICODE_VERSION="18.0.0"' -o $t test/$t.c tests.o -l utf8proc
		case $t in
		normtest) ./$t ../NormalizationTest.txt ;;
		graphemetest) ./$t ../GraphemeBreakTest.txt ;;
		*) ./$t ;;
		esac
	done
}
