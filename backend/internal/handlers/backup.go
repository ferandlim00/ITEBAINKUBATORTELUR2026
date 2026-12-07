package handlers

import (
	"bytes"
	"database/sql"
	"encoding/json"
	"fmt"
	"strings"
	"time"

	"backend/internal/config"
	"backend/internal/database"
	"backend/internal/middleware"

	"github.com/gofiber/fiber/v3"
)

// BackupHandler exports full MySQL database backups in SQL or JSON format without requiring mysqldump.
type BackupHandler struct {
	db  *sql.DB
	cfg *config.Config
}

// NewBackupHandler creates a new BackupHandler.
func NewBackupHandler(db *sql.DB, cfg *config.Config) *BackupHandler {
	return &BackupHandler{db: db, cfg: cfg}
}

var backupTables = []string{
	"users",
	"device_settings",
	"notification_settings",
	"device_state",
	"alerts",
	"commands",
	"audit_logs",
	"telemetry_history",
	"incubation_cycles",
}

// DownloadBackup handles GET /api/settings/backup?format=sql|json.
func (h *BackupHandler) DownloadBackup(c fiber.Ctx) error {
	user := middleware.CurrentUser(c)
	format := strings.ToLower(strings.TrimSpace(c.Query("format", "sql")))
	ts := time.Now().UTC().Format("20060102_150405")

	if format == "json" {
		payload, err := h.exportJSON()
		if err != nil {
			return c.Status(fiber.StatusInternalServerError).JSON(fiber.Map{
				"message": "Gagal membuat cadangan JSON database: " + err.Error(),
			})
		}
		database.WriteAuditLog(h.db, user.Username, "config_change", "Backup database diunduh (format JSON)")
		filename := fmt.Sprintf("smart_hatchery_backup_%s.json", ts)
		c.Set("Content-Type", "application/json; charset=utf-8")
		c.Set("Content-Disposition", fmt.Sprintf("attachment; filename=%q", filename))
		return c.Send(payload)
	}

	sqlBytes, err := h.exportSQL()
	if err != nil {
		return c.Status(fiber.StatusInternalServerError).JSON(fiber.Map{
			"message": "Gagal membuat cadangan SQL database: " + err.Error(),
		})
	}
	database.WriteAuditLog(h.db, user.Username, "config_change", "Backup database diunduh (format SQL)")
	filename := fmt.Sprintf("smart_hatchery_backup_%s.sql", ts)
	c.Set("Content-Type", "application/sql; charset=utf-8")
	c.Set("Content-Disposition", fmt.Sprintf("attachment; filename=%q", filename))
	return c.Send(sqlBytes)
}

func (h *BackupHandler) exportSQL() ([]byte, error) {
	var buf bytes.Buffer
	nowStr := time.Now().UTC().Format(time.RFC3339)
	buf.WriteString("-- ============================================================\n")
	buf.WriteString("-- SMART HATCHERY DATABASE BACKUP\n")
	buf.WriteString(fmt.Sprintf("-- Generated At (UTC): %s\n", nowStr))
	buf.WriteString(fmt.Sprintf("-- Database Name     : %s\n", h.cfg.DBName))
	buf.WriteString("-- ============================================================\n\n")
	buf.WriteString("SET NAMES utf8mb4;\n")
	buf.WriteString("SET FOREIGN_KEY_CHECKS = 0;\n\n")

	for _, tbl := range backupTables {
		var tblName, createStmt string
		if err := h.db.QueryRow(fmt.Sprintf("SHOW CREATE TABLE `%s`", tbl)).Scan(&tblName, &createStmt); err != nil {
			continue
		}

		buf.WriteString(fmt.Sprintf("-- ----------------------------\n-- Table structure for `%s`\n-- ----------------------------\n", tbl))
		buf.WriteString(fmt.Sprintf("DROP TABLE IF EXISTS `%s`;\n", tbl))
		buf.WriteString(createStmt + ";\n\n")

		rows, err := h.db.Query(fmt.Sprintf("SELECT * FROM `%s`", tbl))
		if err != nil {
			return nil, err
		}

		cols, err := rows.Columns()
		if err != nil {
			rows.Close()
			return nil, err
		}

		colQuoted := make([]string, len(cols))
		for i, col := range cols {
			colQuoted[i] = "`" + col + "`"
		}

		rawVals := make([]sql.RawBytes, len(cols))
		scanArgs := make([]any, len(cols))
		for i := range rawVals {
			scanArgs[i] = &rawVals[i]
		}

		rowCount := 0
		for rows.Next() {
			if err := rows.Scan(scanArgs...); err != nil {
				rows.Close()
				return nil, err
			}
			valLiterals := make([]string, len(cols))
			for i, b := range rawVals {
				if b == nil {
					valLiterals[i] = "NULL"
				} else {
					valLiterals[i] = "'" + escapeSQLString(string(b)) + "'"
				}
			}
			buf.WriteString(fmt.Sprintf("INSERT INTO `%s` (%s) VALUES (%s);\n",
				tbl, strings.Join(colQuoted, ", "), strings.Join(valLiterals, ", ")))
			rowCount++
		}
		rows.Close()
		if rowCount > 0 {
			buf.WriteString("\n")
		}
	}

	buf.WriteString("SET FOREIGN_KEY_CHECKS = 1;\n")
	return buf.Bytes(), nil
}

func (h *BackupHandler) exportJSON() ([]byte, error) {
	tablesData := make(map[string][]map[string]any, len(backupTables))

	for _, tbl := range backupTables {
		rows, err := h.db.Query(fmt.Sprintf("SELECT * FROM `%s`", tbl))
		if err != nil {
			continue
		}
		cols, err := rows.Columns()
		if err != nil {
			rows.Close()
			return nil, err
		}

		rawVals := make([]sql.RawBytes, len(cols))
		scanArgs := make([]any, len(cols))
		for i := range rawVals {
			scanArgs[i] = &rawVals[i]
		}

		tableRows := make([]map[string]any, 0)
		for rows.Next() {
			if err := rows.Scan(scanArgs...); err != nil {
				rows.Close()
				return nil, err
			}
			entry := make(map[string]any, len(cols))
			for i, col := range cols {
				if rawVals[i] == nil {
					entry[col] = nil
				} else {
					entry[col] = string(rawVals[i])
				}
			}
			tableRows = append(tableRows, entry)
		}
		rows.Close()
		tablesData[tbl] = tableRows
	}

	doc := map[string]any{
		"generated_at": time.Now().UTC().Format(time.RFC3339),
		"database":     h.cfg.DBName,
		"device_id":    h.cfg.DeviceID,
		"tables":       tablesData,
	}
	return json.MarshalIndent(doc, "", "  ")
}

func escapeSQLString(s string) string {
	var b strings.Builder
	b.Grow(len(s) + 8)
	for i := 0; i < len(s); i++ {
		switch s[i] {
		case 0:
			b.WriteString(`\0`)
		case '\n':
			b.WriteString(`\n`)
		case '\r':
			b.WriteString(`\r`)
		case '\\':
			b.WriteString(`\\`)
		case '\'':
			b.WriteString(`\'`)
		case '"':
			b.WriteString(`\"`)
		case '\x1a':
			b.WriteString(`\Z`)
		default:
			b.WriteByte(s[i])
		}
	}
	return b.String()
}
