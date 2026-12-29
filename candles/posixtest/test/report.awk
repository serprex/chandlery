# Reads missing.txt, differs.txt & what one.sh printed, with file as 1, 2 & 3. Prints how many went how, & what isn't as those two files say. Then it fails
file < 3 && (/^#/ || !NF) { next }
file == 1 { lack[$0]; next }
file == 2 { if (sub(/^~/, "")) maybe[$0]; differs[$0]; next }
{
	how = $1
	t = $2
	sub(/:$/, "", t)
	if (how == "unbuilt") {
		# the name that the compiler didn't know
		s = $0
		sub(/.*error: /, "", s)
		sub(/^#error |^struct |^there's no member /, "", s)
		gsub(/'/, "", s)
		sub(/[: ].*/, "", s)
		for (l in lack) if (s ~ "^(" l ")$") { how = "missing"; used[l] }
	}
	n[how]++
	if (how == "ok" || how == "missing" || how == "unsupported" || how == "untested") next
	if (t in differs) seen[t]
	else { print; bad = 1 }
}
END {
	for (t in differs) if (!(t in seen) && !(t in maybe)) { print t " is in differs.txt, but didn't fail"; bad = 1 }
	for (l in lack) if (!(l in used)) { print l " is in missing.txt, but nothing lacked it"; bad = 1 }
	for (how in n) printf "%s %s, ", n[how], how
	print FNR " in all"
	exit bad
}
