//go:build !linux

package main

// Production runs on Linux. Local tests also check write and sync errors.
func room(home string, needed int64) bool { return true }
