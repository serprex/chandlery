# DejaVu, fonts with & without serifs, & one whose letters are all as wide. They're in /usr/share/fonts/dejavu, & libfreetype draws them
version=2.37
source='https://github.com/dejavu-fonts/dejavu-fonts/releases/download/version_2_37/dejavu-fonts-ttf-2.37.zip 7576310b219e04159d35ff61dd4a4ec4cdba4f35c00e002a136f00e96a908b0a'
tools='posix bsdtar'
build() {
	d=dejavu-fonts-ttf-$version to=$root/usr/share/fonts/dejavu
	mkdir -p "$to"
	# not those that are condensed, which are close to these
	set --
	for f in Sans Sans-Bold Sans-Oblique Sans-BoldOblique SansMono SansMono-Bold SansMono-Oblique SansMono-BoldOblique \
		Serif Serif-Bold Serif-Italic Serif-BoldItalic; do
		set -- "$@" $d/ttf/DejaVu$f.ttf
	done
	bsdunzip -jq -d "$to" $d.zip "$@" $d/LICENSE
}
