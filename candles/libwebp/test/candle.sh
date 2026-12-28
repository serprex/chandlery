# It reads upstream's picture as it should look, & what it packs without loss is as it was
tools="$tools posix-xsi"
build() {
	c17 -o webp webp.c -l webp -l m
	d=../libwebp-$version/examples
	./webp $d/test.webp $d/test_ref.ppm
}
