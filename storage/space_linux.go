package main

import "golang.org/x/sys/unix"

// Keep a free-space reserve for the existing sites and mail.
func room(home string, needed int64) bool {
	var st unix.Statfs_t
	return needed >= 0 && unix.Statfs(home, &st) == nil && int64(st.Bavail)*st.Bsize-needed >= 10<<30
}
