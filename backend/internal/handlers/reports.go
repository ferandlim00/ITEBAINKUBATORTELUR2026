package handlers

import (
	"bytes"
	"database/sql"
	"encoding/csv"
	"encoding/json"
	"fmt"
	"math"
	"strconv"
	"strings"
	"time"

	"backend/internal/config"
	"backend/internal/database"
	"backend/internal/middleware"
	"backend/internal/models"

	"github.com/gofiber/fiber/v3"
)

// ReportsHandler serves per-incubation cycle history and downloadable CSV/JSON reports.
type ReportsHandler struct {
	db  *sql.DB
	cfg *config.Config
}

// NewReportsHandler creates a new ReportsHandler.
func NewReportsHandler(db *sql.DB, cfg *config.Config) *ReportsHandler {
	return &ReportsHandler{db: db, cfg: cfg}
}

func syncIncubationCycleRecord(db *sql.DB, deviceID string, p models.DeviceTelemetryPayload, incStarted, incFinish sql.NullTime, now time.Time) {
	status := defaultIfEmpty(p.Incubation.Status, "idle")
	day := 1
	if p.Incubation.CurrentDay != nil && *p.Incubation.CurrentDay >= 1 {
		day = *p.Incubation.CurrentDay
	}
	totalDays := 21
	if p.Incubation.TotalDays != nil && *p.Incubation.TotalDays >= 1 {
		totalDays = *p.Incubation.TotalDays
	}

	var activeID int64
	err := db.QueryRow(
		`SELECT id FROM incubation_cycles WHERE device_id = ? AND status = 'running' ORDER BY id DESC LIMIT 1`,
		deviceID,
	).Scan(&activeID)

	if status == "running" {
		startAt := now
		if incStarted.Valid {
			startAt = incStarted.Time.UTC()
		}
		finishAt := startAt.Add(time.Duration(totalDays) * 24 * time.Hour)
		if incFinish.Valid {
			finishAt = incFinish.Time.UTC()
		}

		if err == sql.ErrNoRows {
			var count int
			_ = db.QueryRow(`SELECT COUNT(*) FROM incubation_cycles WHERE device_id = ?`, deviceID).Scan(&count)
			wib := time.FixedZone("WIB", 7*3600)
			batchName := fmt.Sprintf("Inkubasi #%d (%s)", count+1, startAt.In(wib).Format("02 Jan 2006"))
			_, _ = db.Exec(
				`INSERT INTO incubation_cycles (device_id, batch_name, status, start_day, last_day, total_days, started_at, finish_at, target_temperature)
				 VALUES (?, ?, 'running', ?, ?, ?, ?, ?, ?)`,
				deviceID, batchName, day, day, totalDays, startAt, finishAt, p.TargetTemperature,
			)
		} else if err == nil {
			_, _ = db.Exec(
				`UPDATE incubation_cycles
				 SET last_day = ?, total_days = ?, started_at = ?, finish_at = ?, target_temperature = ?, updated_at = UTC_TIMESTAMP()
				 WHERE id = ?`,
				day, totalDays, startAt, finishAt, p.TargetTemperature, activeID,
			)
		}
		return
	}

	if err == nil {
		if status == "finished" {
			_, _ = db.Exec(
				`UPDATE incubation_cycles SET status = 'finished', last_day = ?, ended_at = ?, updated_at = UTC_TIMESTAMP() WHERE id = ?`,
				totalDays, now, activeID,
			)
		} else if status == "idle" {
			_, _ = db.Exec(
				`UPDATE incubation_cycles SET status = 'stopped', ended_at = ?, updated_at = UTC_TIMESTAMP() WHERE id = ?`,
				now, activeID,
			)
		}
	}
}

func ensureActiveStateCycleSeeded(db *sql.DB, deviceID string) {
	var status string
	var incDay, incTotal sql.NullInt64
	var incStart, incFinish sql.NullTime
	var targetTemp float64
	if err := db.QueryRow(
		`SELECT incubation_status, incubation_current_day, incubation_total_days, incubation_started_at, incubation_finish_at, target_temperature
		 FROM device_state WHERE device_id = ? LIMIT 1`,
		deviceID,
	).Scan(&status, &incDay, &incTotal, &incStart, &incFinish, &targetTemp); err != nil {
		return
	}
	if status != "running" && status != "finished" {
		return
	}
	if !incStart.Valid {
		return
	}
	var exists int
	if err := db.QueryRow(
		`SELECT COUNT(*) FROM incubation_cycles WHERE device_id = ? AND ABS(TIMESTAMPDIFF(SECOND, started_at, ?)) < 60`,
		deviceID, incStart.Time.UTC(),
	).Scan(&exists); err == nil && exists > 0 {
		return
	}
	day := 1
	if incDay.Valid && incDay.Int64 > 0 {
		day = int(incDay.Int64)
	}
	total := 21
	if incTotal.Valid && incTotal.Int64 > 0 {
		total = int(incTotal.Int64)
	}
	finish := incStart.Time.UTC().Add(time.Duration(total) * 24 * time.Hour)
	if incFinish.Valid {
		finish = incFinish.Time.UTC()
	}
	var endedAt any
	if status == "finished" {
		endedAt = finish
	}
	var count int
	_ = db.QueryRow(`SELECT COUNT(*) FROM incubation_cycles WHERE device_id = ?`, deviceID).Scan(&count)
	wib := time.FixedZone("WIB", 7*3600)
	batchName := fmt.Sprintf("Inkubasi #%d (%s)", count+1, incStart.Time.UTC().In(wib).Format("02 Jan 2006"))
	_, _ = db.Exec(
		`INSERT INTO incubation_cycles (device_id, batch_name, status, start_day, last_day, total_days, started_at, finish_at, ended_at, target_temperature)
		 VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)`,
		deviceID, batchName, status, 1, day, total, incStart.Time.UTC(), finish, endedAt, targetTemp,
	)
}

func (h *ReportsHandler) queryCycleSummaries(fromRaw, toRaw, statusFilter string) ([]models.IncubationCycleSummary, int, string) {
	ensureActiveStateCycleSeeded(h.db, h.cfg.DeviceID)

	clauses := []string{"device_id = ?"}
	args := []any{h.cfg.DeviceID}

	if fromRaw != "" {
		t, err := parseFlexibleISO(fromRaw)
		if err != nil {
			return nil, fiber.StatusBadRequest, "Parameter 'from' harus berformat ISO 8601 UTC."
		}
		clauses = append(clauses, "started_at >= ?")
		args = append(args, t.UTC())
	}
	if toRaw != "" {
		t, err := parseFlexibleISO(toRaw)
		if err != nil {
			return nil, fiber.StatusBadRequest, "Parameter 'to' harus berformat ISO 8601 UTC."
		}
		clauses = append(clauses, "started_at <= ?")
		args = append(args, t.UTC())
	}
	if statusFilter != "" && statusFilter != "semua" {
		switch statusFilter {
		case "running", "finished", "stopped":
			clauses = append(clauses, "status = ?")
			args = append(args, statusFilter)
		default:
			return nil, fiber.StatusBadRequest, "Filter status siklus tidak valid."
		}
	}

	q := `SELECT id, batch_name, status, start_day, last_day, total_days, started_at, finish_at, ended_at, target_temperature, notes
		  FROM incubation_cycles
		  WHERE ` + strings.Join(clauses, " AND ") + `
		  ORDER BY started_at DESC, id DESC
		  LIMIT 200`

	rows, err := h.db.Query(q, args...)
	if err != nil {
		return nil, fiber.StatusInternalServerError, "Gagal mengambil daftar siklus inkubasi."
	}
	defer rows.Close()

	type rawCycle struct {
		item    models.IncubationCycleSummary
		startAt time.Time
		endAt   time.Time
	}
	var list []rawCycle
	now := time.Now().UTC()

	for rows.Next() {
		var rc rawCycle
		var finishT time.Time
		var endedNull sql.NullTime
		if err := rows.Scan(
			&rc.item.ID, &rc.item.BatchName, &rc.item.Status,
			&rc.item.StartDay, &rc.item.LastDay, &rc.item.TotalDays,
			&rc.startAt, &finishT, &endedNull,
			&rc.item.TargetTemperature, &rc.item.Notes,
		); err != nil {
			return nil, fiber.StatusInternalServerError, "Gagal membaca data siklus inkubasi."
		}
		rc.item.StartedAt = rc.startAt.UTC().Format(time.RFC3339)
		rc.item.FinishAt = finishT.UTC().Format(time.RFC3339)
		if endedNull.Valid {
			s := endedNull.Time.UTC().Format(time.RFC3339)
			rc.item.EndedAt = &s
			rc.endAt = endedNull.Time.UTC()
		} else {
			rc.endAt = now
		}
		list = append(list, rc)
	}

	out := make([]models.IncubationCycleSummary, 0, len(list))
	for _, rc := range list {
		var avgT, minT, maxT, avgH, minH, maxH sql.NullFloat64
		var sampleCount int
		_ = h.db.QueryRow(
			`SELECT COUNT(*), AVG(temperature), MIN(temperature), MAX(temperature), AVG(humidity), MIN(humidity), MAX(humidity)
			 FROM telemetry_history
			 WHERE device_id = ? AND recorded_at >= ? AND recorded_at <= ?`,
			h.cfg.DeviceID, rc.startAt.UTC(), rc.endAt.UTC(),
		).Scan(&sampleCount, &avgT, &minT, &maxT, &avgH, &minH, &maxH)

		rc.item.SampleCount = sampleCount
		rc.item.AvgTemp = roundNullFloat(avgT, 2)
		rc.item.MinTemp = roundNullFloat(minT, 2)
		rc.item.MaxTemp = roundNullFloat(maxT, 2)
		rc.item.AvgHumidity = roundNullFloat(avgH, 1)
		rc.item.MinHumidity = roundNullFloat(minH, 1)
		rc.item.MaxHumidity = roundNullFloat(maxH, 1)

		_ = h.db.QueryRow(
			`SELECT COUNT(*) FROM alerts WHERE device_id = ? AND created_at >= ? AND created_at <= ?`,
			h.cfg.DeviceID, rc.startAt.UTC(), rc.endAt.UTC(),
		).Scan(&rc.item.AlertCount)

		out = append(out, rc.item)
	}

	return out, 0, ""
}

func roundNullFloat(v sql.NullFloat64, decimals int) *float64 {
	if !v.Valid {
		return nil
	}
	pow := math.Pow10(decimals)
	r := math.Round(v.Float64*pow) / pow
	return &r
}

func fmtPtrFloat(v *float64, decimals int) string {
	if v == nil {
		return "-"
	}
	return strconv.FormatFloat(*v, 'f', decimals, 64)
}

// GetIncubationCycles handles GET /api/incubation-cycles.
func (h *ReportsHandler) GetIncubationCycles(c fiber.Ctx) error {
	cycles, code, errMsg := h.queryCycleSummaries(
		strings.TrimSpace(c.Query("from")),
		strings.TrimSpace(c.Query("to")),
		strings.TrimSpace(c.Query("status")),
	)
	if errMsg != "" {
		return c.Status(code).JSON(fiber.Map{"message": errMsg})
	}
	return c.JSON(cycles)
}

// DownloadAllCyclesReport handles GET /api/incubation-cycles/report?from=&to=&status=&format=csv|json.
func (h *ReportsHandler) DownloadAllCyclesReport(c fiber.Ctx) error {
	user := middleware.CurrentUser(c)
	format := strings.ToLower(strings.TrimSpace(c.Query("format", "csv")))
	cycles, code, errMsg := h.queryCycleSummaries(
		strings.TrimSpace(c.Query("from")),
		strings.TrimSpace(c.Query("to")),
		strings.TrimSpace(c.Query("status")),
	)
	if errMsg != "" {
		return c.Status(code).JSON(fiber.Map{"message": errMsg})
	}

	ts := time.Now().UTC().Format("20060102_150405")
	if format == "json" {
		doc := map[string]any{
			"generated_at": time.Now().UTC().Format(time.RFC3339),
			"device_id":    h.cfg.DeviceID,
			"total_cycles": len(cycles),
			"cycles":       cycles,
		}
		payload, _ := json.MarshalIndent(doc, "", "  ")
		database.WriteAuditLog(h.db, user.Username, "config_change", "Rekap laporan seluruh inkubasi diunduh (JSON)")
		filename := fmt.Sprintf("rekap_inkubasi_%s.json", ts)
		c.Set("Content-Type", "application/json; charset=utf-8")
		c.Set("Content-Disposition", fmt.Sprintf("attachment; filename=%q", filename))
		return c.Send(payload)
	}

	var buf bytes.Buffer
	buf.Write([]byte{0xEF, 0xBB, 0xBF}) // UTF-8 BOM agar Excel membuka karakter Indonesia dengan rapi
	w := csv.NewWriter(&buf)
	_ = w.Write([]string{
		"ID", "Nama Batch", "Status", "Hari Mulai", "Hari Terakhir", "Total Hari",
		"Waktu Mulai (UTC)", "Estimasi Selesai (UTC)", "Waktu Berakhir (UTC)",
		"Target Suhu (C)", "Rata-rata Suhu (C)", "Suhu Min (C)", "Suhu Maks (C)",
		"Rata-rata Kelembapan (%)", "Kelembapan Min (%)", "Kelembapan Maks (%)",
		"Jumlah Sampel Sensor", "Jumlah Peringatan",
	})
	for _, cy := range cycles {
		ended := "-"
		if cy.EndedAt != nil {
			ended = *cy.EndedAt
		}
		_ = w.Write([]string{
			strconv.FormatInt(cy.ID, 10),
			cy.BatchName,
			cy.Status,
			strconv.Itoa(cy.StartDay),
			strconv.Itoa(cy.LastDay),
			strconv.Itoa(cy.TotalDays),
			cy.StartedAt,
			cy.FinishAt,
			ended,
			strconv.FormatFloat(cy.TargetTemperature, 'f', 1, 64),
			fmtPtrFloat(cy.AvgTemp, 2),
			fmtPtrFloat(cy.MinTemp, 2),
			fmtPtrFloat(cy.MaxTemp, 2),
			fmtPtrFloat(cy.AvgHumidity, 1),
			fmtPtrFloat(cy.MinHumidity, 1),
			fmtPtrFloat(cy.MaxHumidity, 1),
			strconv.Itoa(cy.SampleCount),
			strconv.Itoa(cy.AlertCount),
		})
	}
	w.Flush()

	database.WriteAuditLog(h.db, user.Username, "config_change", "Rekap laporan seluruh inkubasi diunduh (CSV)")
	filename := fmt.Sprintf("rekap_inkubasi_%s.csv", ts)
	c.Set("Content-Type", "text/csv; charset=utf-8")
	c.Set("Content-Disposition", fmt.Sprintf("attachment; filename=%q", filename))
	return c.Send(buf.Bytes())
}

// DownloadCycleReport handles GET /api/incubation-cycles/:id/report?format=csv|json.
func (h *ReportsHandler) DownloadCycleReport(c fiber.Ctx) error {
	user := middleware.CurrentUser(c)
	cycleID, err := strconv.ParseInt(c.Params("id"), 10, 64)
	if err != nil || cycleID <= 0 {
		return c.Status(fiber.StatusBadRequest).JSON(fiber.Map{"message": "ID siklus inkubasi tidak valid."})
	}
	format := strings.ToLower(strings.TrimSpace(c.Query("format", "csv")))

	cycles, code, errMsg := h.queryCycleSummaries("", "", "")
	if errMsg != "" {
		return c.Status(code).JSON(fiber.Map{"message": errMsg})
	}

	var target *models.IncubationCycleSummary
	for i := range cycles {
		if cycles[i].ID == cycleID {
			target = &cycles[i]
			break
		}
	}
	if target == nil {
		return c.Status(fiber.StatusNotFound).JSON(fiber.Map{"message": "Siklus inkubasi tidak ditemukan."})
	}

	startT, _ := parseFlexibleISO(target.StartedAt)
	endT := time.Now().UTC()
	if target.EndedAt != nil {
		if t, e := parseFlexibleISO(*target.EndedAt); e == nil {
			endT = t
		}
	}

	// Ambil peringatan selama siklus ini
	alertRows, _ := h.db.Query(
		`SELECT id, type, severity, message, status, created_at
		 FROM alerts
		 WHERE device_id = ? AND created_at >= ? AND created_at <= ?
		 ORDER BY created_at ASC`,
		h.cfg.DeviceID, startT.UTC(), endT.UTC(),
	)
	cycleAlerts := make([]models.AlertItem, 0)
	if alertRows != nil {
		for alertRows.Next() {
			var a models.AlertItem
			var ts time.Time
			if alertRows.Scan(&a.ID, &a.Type, &a.Severity, &a.Message, &a.Status, &ts) == nil {
				a.Timestamp = ts.UTC().Format(time.RFC3339)
				cycleAlerts = append(cycleAlerts, a)
			}
		}
		alertRows.Close()
	}

	// Ambil ringkasan data sensor per jam selama siklus ini
	type hourlyRow struct {
		HourUTC  string  `json:"hour_utc"`
		AvgTemp  float64 `json:"avg_temp"`
		MinTemp  float64 `json:"min_temp"`
		MaxTemp  float64 `json:"max_temp"`
		AvgHum   float64 `json:"avg_humidity"`
		AvgLamp  int     `json:"avg_lamp_intensity"`
		AvgVent  int     `json:"avg_vent_angle"`
		Samples  int     `json:"samples"`
	}
	hourlyData := make([]hourlyRow, 0)
	histRows, _ := h.db.Query(
		`SELECT DATE_FORMAT(recorded_at, '%Y-%m-%d %H:00:00') AS bucket,
		        AVG(temperature), MIN(temperature), MAX(temperature),
		        AVG(humidity), ROUND(AVG(lamp_intensity)), ROUND(AVG(vent_angle)), COUNT(*)
		 FROM telemetry_history
		 WHERE device_id = ? AND recorded_at >= ? AND recorded_at <= ?
		 GROUP BY bucket
		 ORDER BY bucket ASC`,
		h.cfg.DeviceID, startT.UTC(), endT.UTC(),
	)
	if histRows != nil {
		for histRows.Next() {
			var hr hourlyRow
			if histRows.Scan(&hr.HourUTC, &hr.AvgTemp, &hr.MinTemp, &hr.MaxTemp, &hr.AvgHum, &hr.AvgLamp, &hr.AvgVent, &hr.Samples) == nil {
				hr.AvgTemp = math.Round(hr.AvgTemp*100) / 100
				hr.MinTemp = math.Round(hr.MinTemp*100) / 100
				hr.MaxTemp = math.Round(hr.MaxTemp*100) / 100
				hr.AvgHum = math.Round(hr.AvgHum*10) / 10
				hourlyData = append(hourlyData, hr)
			}
		}
		histRows.Close()
	}

	if format == "json" {
		doc := map[string]any{
			"generated_at":  time.Now().UTC().Format(time.RFC3339),
			"device_id":     h.cfg.DeviceID,
			"cycle":         target,
			"alerts":        cycleAlerts,
			"hourly_sensor": hourlyData,
		}
		payload, _ := json.MarshalIndent(doc, "", "  ")
		database.WriteAuditLog(h.db, user.Username, "config_change", fmt.Sprintf("Laporan siklus %s diunduh (JSON)", target.BatchName))
		filename := fmt.Sprintf("laporan_inkubasi_%d.json", target.ID)
		c.Set("Content-Type", "application/json; charset=utf-8")
		c.Set("Content-Disposition", fmt.Sprintf("attachment; filename=%q", filename))
		return c.Send(payload)
	}

	var buf bytes.Buffer
	buf.Write([]byte{0xEF, 0xBB, 0xBF})
	w := csv.NewWriter(&buf)

	_ = w.Write([]string{"LAPORAN SIKLUS INKUBASI SMART HATCHERY"})
	_ = w.Write([]string{"Nama Batch", target.BatchName})
	_ = w.Write([]string{"Status", target.Status})
	_ = w.Write([]string{"Hari Mulai / Terakhir", fmt.Sprintf("Hari %d s/d Hari %d (dari %d)", target.StartDay, target.LastDay, target.TotalDays)})
	_ = w.Write([]string{"Waktu Mulai (UTC)", target.StartedAt})
	endedStr := "-"
	if target.EndedAt != nil {
		endedStr = *target.EndedAt
	}
	_ = w.Write([]string{"Waktu Berakhir (UTC)", endedStr})
	_ = w.Write([]string{"Target Suhu (C)", strconv.FormatFloat(target.TargetTemperature, 'f', 1, 64)})
	_ = w.Write([]string{"Rata-rata / Min / Maks Suhu (C)", fmt.Sprintf("%s / %s / %s", fmtPtrFloat(target.AvgTemp, 2), fmtPtrFloat(target.MinTemp, 2), fmtPtrFloat(target.MaxTemp, 2))})
	_ = w.Write([]string{"Rata-rata / Min / Maks Kelembapan (%)", fmt.Sprintf("%s / %s / %s", fmtPtrFloat(target.AvgHumidity, 1), fmtPtrFloat(target.MinHumidity, 1), fmtPtrFloat(target.MaxHumidity, 1))})
	_ = w.Write([]string{"Total Sampel Sensor / Total Peringatan", fmt.Sprintf("%d / %d", target.SampleCount, target.AlertCount)})
	_ = w.Write([]string{})

	_ = w.Write([]string{"RIWAYAT PERINGATAN SELAMA SIKLUS"})
	_ = w.Write([]string{"Waktu (UTC)", "Jenis", "Tingkat", "Status", "Pesan"})
	if len(cycleAlerts) == 0 {
		_ = w.Write([]string{"-", "-", "-", "-", "Tidak ada peringatan selama siklus ini."})
	} else {
		for _, a := range cycleAlerts {
			_ = w.Write([]string{a.Timestamp, a.Type, a.Severity, a.Status, a.Message})
		}
	}
	_ = w.Write([]string{})

	_ = w.Write([]string{"REKAP DATA SENSOR PER JAM"})
	_ = w.Write([]string{"Jam (UTC)", "Suhu Rata2 (C)", "Suhu Min (C)", "Suhu Maks (C)", "Kelembapan Rata2 (%)", "Lampu Rata2 (%)", "Ventilasi Rata2 (deg)", "Jumlah Sampel"})
	for _, hr := range hourlyData {
		_ = w.Write([]string{
			hr.HourUTC,
			strconv.FormatFloat(hr.AvgTemp, 'f', 2, 64),
			strconv.FormatFloat(hr.MinTemp, 'f', 2, 64),
			strconv.FormatFloat(hr.MaxTemp, 'f', 2, 64),
			strconv.FormatFloat(hr.AvgHum, 'f', 1, 64),
			strconv.Itoa(hr.AvgLamp),
			strconv.Itoa(hr.AvgVent),
			strconv.Itoa(hr.Samples),
		})
	}
	w.Flush()

	database.WriteAuditLog(h.db, user.Username, "config_change", fmt.Sprintf("Laporan siklus %s diunduh (CSV)", target.BatchName))
	filename := fmt.Sprintf("laporan_inkubasi_%d.csv", target.ID)
	c.Set("Content-Type", "text/csv; charset=utf-8")
	c.Set("Content-Disposition", fmt.Sprintf("attachment; filename=%q", filename))
	return c.Send(buf.Bytes())
}
