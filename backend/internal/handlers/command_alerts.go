package handlers

import (
	"database/sql"
	"fmt"
	"strings"
	"time"

	"backend/internal/config"
	"backend/internal/database"
	"backend/internal/models"
	"backend/internal/services"
)

const commandFailCooldown = 1 * time.Minute

type timedOutCommand struct {
	ID     int64
	Target string
	Action string
}

// expireTimedOutCommands marks dispatched commands older than 60s as failed, opens a command_failed alert, writes an audit log, and dispatches FCM.
func expireTimedOutCommands(db *sql.DB, cfg *config.Config, fcm *services.FCMNotifier) {
	rows, err := db.Query(
		`SELECT id, target, action
		 FROM commands
		 WHERE device_id = ? AND status = 'dispatched'
		   AND created_at < DATE_SUB(UTC_TIMESTAMP(), INTERVAL 60 SECOND)
		 ORDER BY id ASC`,
		cfg.DeviceID,
	)
	if err != nil {
		return
	}

	expired := make([]timedOutCommand, 0)
	for rows.Next() {
		var item timedOutCommand
		if err := rows.Scan(&item.ID, &item.Target, &item.Action); err == nil {
			expired = append(expired, item)
		}
	}
	rows.Close()

	if len(expired) == 0 {
		return
	}

	notifCfg := loadNotificationSettings(db, cfg, fcm)
	for _, cmd := range expired {
		res, updErr := db.Exec(
			`UPDATE commands SET status = 'failed', updated_at = UTC_TIMESTAMP()
			 WHERE id = ? AND device_id = ? AND status = 'dispatched'`,
			cmd.ID, cfg.DeviceID,
		)
		if updErr != nil {
			continue
		}
		if affected, _ := res.RowsAffected(); affected == 0 {
			continue
		}

		alertMsg := fmt.Sprintf(
			"Perintah kontrol #%d (%s → %s) gagal karena tidak dikonfirmasi ESP32 lewat batas waktu 60 detik. Periksa koneksi Wi-Fi dan catu daya perangkat.",
			cmd.ID, formatCommandTargetLabel(cmd.Target), cmd.Action,
		)
		auditMsg := fmt.Sprintf("Perintah #%d (%s/%s) gagal: timeout ACK > 60 detik", cmd.ID, cmd.Target, cmd.Action)
		database.WriteAuditLog(db, "system", "command", auditMsg)
		upsertCommandFailedAlert(db, fcm, cfg.DeviceID, cmd.ID, alertMsg, notifCfg)
	}
}

// handleDeviceCommandOutcome updates commands table and raises/resolves command_failed alerts when ESP32 reports last_command.
func handleDeviceCommandOutcome(db *sql.DB, cfg *config.Config, fcm *services.FCMNotifier, deviceID string, lastCmd *models.LastCommandInfo) {
	if lastCmd == nil || lastCmd.ID <= 0 {
		return
	}
	status := strings.TrimSpace(lastCmd.Status)
	if status != "executed" && status != "failed" {
		return
	}

	res, err := db.Exec(
		`UPDATE commands SET status = ?, updated_at = UTC_TIMESTAMP()
		 WHERE id = ? AND device_id = ? AND status = 'dispatched'`,
		status, lastCmd.ID, deviceID,
	)
	if err != nil {
		return
	}
	affected, _ := res.RowsAffected()

	if status == "executed" {
		if affected > 0 {
			_, _ = db.Exec(
				`UPDATE alerts SET status = 'resolved', resolved_at = UTC_TIMESTAMP()
				 WHERE device_id = ? AND type = 'command_failed' AND status = 'active'`,
				deviceID,
			)
		}
		return
	}

	// status == "failed"
	if affected > 0 {
		notifCfg := loadNotificationSettings(db, cfg, fcm)
		targetLbl := formatCommandTargetLabel(lastCmd.Target)
		actLbl := defaultIfEmpty(lastCmd.Action, "-")
		alertMsg := fmt.Sprintf(
			"Perintah kontrol #%d (%s → %s) ditolak atau gagal dieksekusi oleh ESP32. Periksa status siklus/aktuator perangkat.",
			lastCmd.ID, targetLbl, actLbl,
		)
		auditMsg := fmt.Sprintf("Perintah #%d (%s/%s) ditolak/gagal dijalankan oleh ESP32", lastCmd.ID, lastCmd.Target, actLbl)
		database.WriteAuditLog(db, "device", "command", auditMsg)
		upsertCommandFailedAlert(db, fcm, deviceID, lastCmd.ID, alertMsg, notifCfg)
	}
}

func upsertCommandFailedAlert(db *sql.DB, fcm *services.FCMNotifier, deviceID string, cmdID int64, message string, notifCfg models.NotificationSettings) {
	// Resolve any previous active command_failed alert so the new failure creates a fresh timestamped alert record
	_, _ = db.Exec(
		`UPDATE alerts SET status = 'resolved', resolved_at = UTC_TIMESTAMP()
		 WHERE device_id = ? AND type = 'command_failed' AND status = 'active'`,
		deviceID,
	)
	_, err := db.Exec(
		`INSERT INTO alerts (device_id, type, severity, message, status, created_at)
		 VALUES (?, 'command_failed', 'high', ?, 'active', UTC_TIMESTAMP())`,
		deviceID, message,
	)
	if err == nil && notifCfg.FCMEnabled && notifCfg.CommandFailed && fcm != nil {
		cooldownKey := fmt.Sprintf("alert:%s:command_failed:%d", deviceID, cmdID)
		fcm.SendWithCooldown(cooldownKey, "command_failed", "high", message, commandFailCooldown)
	}
}

func formatCommandTargetLabel(target string) string {
	switch strings.TrimSpace(target) {
	case "incubation":
		return "Siklus Inkubasi"
	case "lamp":
		return "Lampu Pemanas"
	case "ventilation":
		return "Ventilasi MG90S"
	case "turning":
		return "Pembalik Telur"
	case "buzzer":
		return "Buzzer Alarm"
	default:
		return defaultIfEmpty(target, "Perangkat")
	}
}
