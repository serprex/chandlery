# It draws letters of each font in dejavu, with the hints of the font & with its own
tools="$tools posix-xsi dejavu"
source=
build() {
	c17 -o draw draw.c -l freetype -l m
	./draw /usr/share/fonts/dejavu/*.ttf
	./draw /usr/share/fonts/dejavu/DejaVuSans-Bold.ttf show >shown
	diff shown H.txt
}
