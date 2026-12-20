package main

import (
	"embed"
	"html/template"
	"net/http"
	"time"
)

//go:embed web/*
var portal embed.FS

func (s *server) handler() http.Handler {
	m := http.NewServeMux()
	index := template.Must(template.ParseFS(portal, "web/index.html"))
	m.HandleFunc("GET /{$}", func(w http.ResponseWriter, r *http.Request) {
		s.Lock()
		custom := len(s.db.HeaderLogo) != 0
		s.Unlock()
		w.Header().Set("Content-Type", "text/html; charset=utf-8")
		index.Execute(w, custom)
	})
	m.HandleFunc("GET /logo.png", func(w http.ResponseWriter, r *http.Request) {
		s.Lock()
		logo := s.db.HeaderLogo
		s.Unlock()
		if len(logo) == 0 {
			http.Redirect(w, r, "/logo.svg", http.StatusFound)
			return
		}
		w.Header().Set("Content-Type", "image/png")
		w.Write(logo)
	})
	for file, mime := range map[string]string{
		"style.css":   "text/css",
		"app.js":      "text/javascript",
		"sync.js":     "text/javascript",
		"labels.json": "application/json",
		"logo.svg":    "image/svg+xml",
		"favicon.ico": "image/x-icon",
	} {
		data, err := portal.ReadFile("web/" + file)
		if err != nil {
			panic(err)
		}
		route := "/" + file
		m.HandleFunc("GET "+route, func(w http.ResponseWriter, r *http.Request) {
			w.Header().Set("Content-Type", mime)
			w.Write(data)
		})
	}
	m.HandleFunc("POST /api/login", s.login)
	m.HandleFunc("POST /api/admin/logins", s.loginHistory)
	m.HandleFunc("POST /api/theme", s.setTheme)
	m.HandleFunc("POST /api/pair", s.pair)
	m.HandleFunc("POST /api/link", s.createLink)
	m.HandleFunc("POST /api/resolve", s.resolveLink)
	m.HandleFunc("POST /api/plan", s.publish)
	m.HandleFunc("POST /api/upload", s.publish)
	m.HandleFunc("POST /api/download/device", s.deviceDownload)
	m.HandleFunc("POST /api/download/list", s.deviceDownload)
	m.HandleFunc("POST /api/download/file", s.deviceDownload)
	m.HandleFunc("POST /api/sync/plan", s.webSync)
	m.HandleFunc("POST /api/sync/upload", s.webSync)
	for _, route := range []string{"GET /api/me", "POST /api/logout", "GET /api/admin", "POST /api/admin", "GET /api/list", "GET /overview", "GET /file", "GET /pdf", "GET /thumb", "POST /zip"} {
		m.HandleFunc(route, func(w http.ResponseWriter, r *http.Request) {
			u, ok := s.user(r)
			if !ok {
				reject(w, 401)
				return
			}
			switch route {
			case "GET /api/me":
				reply(w, map[string]any{"Name": u.Name, "Admin": u.Admin, "Theme": u.Theme})
			case "POST /api/logout":
				s.Lock()
				delete(s.sessions, s.sessionID(r))
				s.Unlock()
				http.SetCookie(w, &http.Cookie{Name: s.cookie(), Path: "/", MaxAge: -1, Secure: !s.dev, HttpOnly: true, SameSite: http.SameSiteStrictMode})
				reply(w, true)
			case "GET /api/list", "GET /overview":
				s.listing(w, r, u)
			case "GET /file", "GET /pdf", "GET /thumb":
				s.download(w, r)
			case "POST /zip":
				s.zip(w, r)
			default:
				if !u.Admin {
					reject(w, 403)
					return
				}
				if r.Method == "POST" {
					s.admin(w, r, u)
					return
				}
				s.Lock()
				db := s.db
				s.Unlock()
				users := []map[string]any{}
				devices := []map[string]string{}
				for _, a := range db.Users {
					users = append(users, map[string]any{"ID": a.ID, "Name": a.Name, "Admin": a.Admin, "Disabled": a.Disabled, "Grants": a.Grants, "FileRules": a.FileRules, "GrantVersion": a.grantVersion()})
				}
				for _, d := range db.Devices {
					devices = append(devices, map[string]string{"ID": d.ID, "Source": d.Source, "Identity": d.Identity, "Label": d.Label})
				}
				reply(w, map[string]any{"Users": users, "Devices": devices, "Sources": db.Sources, "LogoVersion": digest(string(db.HeaderLogo)), "CustomLogo": len(db.HeaderLogo) != 0})
			}
		})
	}
	protected := http.NewCrossOriginProtection().Handler(m)
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		h := w.Header()
		h.Set("Content-Security-Policy", "default-src 'self'; img-src 'self' data:; base-uri 'none'; frame-ancestors 'none'; object-src 'none'; form-action 'self'")
		h.Set("Referrer-Policy", "no-referrer")
		h.Set("Cache-Control", "private, no-store")
		h.Set("X-Content-Type-Options", "nosniff")
		h.Set("Cross-Origin-Resource-Policy", "same-origin")
		if !s.dev {
			h.Set("Strict-Transport-Security", "max-age=31536000")
		}
		if r.Method == "POST" && r.URL.Path != "/api/upload" && r.URL.Path != "/api/sync/upload" {
			ctl := http.NewResponseController(w)
			_ = ctl.SetReadDeadline(time.Now().Add(20 * time.Second))
			defer ctl.SetReadDeadline(time.Time{})
		}
		protected.ServeHTTP(w, r)
	})
}
