package main

import (
	"bufio"
	"bytes"
	"encoding/json"
	"errors"
	"log"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"time"
)

const loginDays = 90
const loginPage = 50

type loginEvent struct {
	At      time.Time
	Name    string
	Success bool
}

type loginRecord struct {
	loginEvent
	UserID string
}

type loginFilter struct {
	From, Until, Today, Week time.Time
	User                     string
	Offset                   int
}

type loginReport struct {
	Rows               []loginEvent
	Total, Today, Week int
	More               bool
}

func (s *server) loginFolder() string { return filepath.Join(s.state, "logins") }

func (s *server) recordLogin(id, name string, success bool) {
	s.loginFiles.Lock()
	defer s.loginFiles.Unlock()
	now := time.Now().UTC()
	dir := s.loginFolder()
	err := os.MkdirAll(dir, 0700)
	if err == nil {
		var f *os.File
		f, err = os.OpenFile(filepath.Join(dir, now.Format(time.DateOnly)+".jsonl"), os.O_CREATE|os.O_APPEND|os.O_WRONLY, 0600)
		if err == nil {
			err = json.NewEncoder(f).Encode(loginRecord{loginEvent{now, name, success}, id})
			if e := f.Close(); err == nil {
				err = e
			}
		}
	}
	// A history write failure must not invalidate an otherwise valid login.
	if err != nil {
		log.Print("Could not append sign-in history")
	}
}

// Keep today and the previous 89 UTC dates, including across service restarts.
// Only this writer's strictly dated daily files participate in rotation.
func (s *server) expireLogins(now time.Time) {
	s.loginFiles.Lock()
	defer s.loginFiles.Unlock()
	dir := s.loginFolder()
	entries, err := os.ReadDir(dir)
	if err != nil && !errors.Is(err, os.ErrNotExist) {
		log.Print("Could not list sign-in history")
		return
	}
	oldest := now.UTC().Truncate(24*time.Hour).AddDate(0, 0, 1-loginDays)
	for _, entry := range entries {
		name := entry.Name()
		if !entry.Type().IsRegular() || !strings.HasSuffix(name, ".jsonl") {
			continue
		}
		day, err := time.Parse(time.DateOnly, strings.TrimSuffix(name, ".jsonl"))
		if err == nil && day.Before(oldest) {
			if err = os.Remove(filepath.Join(dir, name)); err != nil {
				log.Print("Could not rotate sign-in history")
			}
		}
	}
}

// Read one UTC day at a time. Hold the independent file lock only for the
// snapshot, never while filtering or sending the response to a browser.
func (s *server) loginDay(day time.Time) ([]loginRecord, error) {
	s.loginFiles.Lock()
	data, err := os.ReadFile(filepath.Join(s.loginFolder(), day.Format(time.DateOnly)+".jsonl"))
	s.loginFiles.Unlock()
	if errors.Is(err, os.ErrNotExist) {
		return nil, nil
	}
	if err != nil {
		return nil, err
	}
	rows := []loginRecord{}
	scanner := bufio.NewScanner(bytes.NewReader(data))
	for scanner.Scan() {
		var row loginRecord
		if err = json.Unmarshal(scanner.Bytes(), &row); err != nil {
			return nil, err
		}
		rows = append(rows, row)
	}
	return rows, scanner.Err()
}

func (s *server) loginHistory(w http.ResponseWriter, r *http.Request) {
	u, ok := s.user(r)
	if !ok {
		reject(w, 401)
		return
	}
	if !u.Admin {
		reject(w, 403)
		return
	}
	var filter loginFilter
	if !read(w, r, &filter) {
		return
	}
	if filter.Offset < 0 || len(filter.User) > 512 || filter.Today.IsZero() || filter.Week.IsZero() ||
		filter.Today.Before(filter.Week) || (!filter.From.IsZero() && !filter.Until.IsZero() && !filter.Until.After(filter.From)) {
		reject(w, 400)
		return
	}
	q := strings.ToLower(strings.TrimSpace(filter.User))
	today, week := map[string]bool{}, map[string]bool{}
	report := loginReport{Rows: []loginEvent{}}
	now := time.Now().UTC()
	for i := 0; i < loginDays; i++ {
		if r.Context().Err() != nil {
			return
		}
		rows, err := s.loginDay(now.AddDate(0, 0, -i))
		if err != nil {
			reject(w, 500)
			return
		}
		for j := len(rows) - 1; j >= 0; j-- {
			row := rows[j]
			if row.Success && row.UserID != "" {
				if !row.At.Before(filter.Today) {
					today[row.UserID] = true
				}
				if !row.At.Before(filter.Week) {
					week[row.UserID] = true
				}
			}
			if row.At.Before(filter.From) || (!filter.Until.IsZero() && !row.At.Before(filter.Until)) ||
				!strings.Contains(strings.ToLower(row.Name), q) {
				continue
			}
			report.Total++
			if report.Total <= filter.Offset {
				continue
			}
			if len(report.Rows) < loginPage {
				report.Rows = append(report.Rows, row.loginEvent)
			} else {
				report.More = true
			}
		}
	}
	report.Today, report.Week = len(today), len(week)
	reply(w, report)
}
