package services

import (
	"bytes"
	"context"
	"fmt"
	"io"
	"log"
	"net/http"
	"strings"
	"time"

	"backend/internal/config"

	mqtt "github.com/eclipse/paho.mqtt.golang"
)

const mqttTelemetryTopic = "hatchery/+/telemetry"

// StartMQTTBridge forwards device telemetry to the authenticated REST handler
// and publishes its command/settings response back to the device.
func StartMQTTBridge(ctx context.Context, cfg *config.Config) error {
	brokerURL := strings.TrimSpace(cfg.MQTTBrokerURL)
	if brokerURL == "" {
		return nil
	}
	if strings.TrimSpace(cfg.MQTTUsername) == "" || cfg.MQTTPassword == "" {
		return fmt.Errorf("MQTT_USERNAME dan MQTT_PASSWORD wajib diisi saat MQTT_BROKER_URL aktif")
	}

	httpClient := &http.Client{Timeout: 8 * time.Second}
	options := mqtt.NewClientOptions().
		AddBroker(brokerURL).
		SetClientID("backend-" + cfg.DeviceID).
		SetUsername(cfg.MQTTUsername).
		SetPassword(cfg.MQTTPassword).
		SetCleanSession(true).
		SetConnectTimeout(5 * time.Second).
		SetConnectRetry(true).
		SetConnectRetryInterval(5 * time.Second).
		SetAutoReconnect(true).
		SetMaxReconnectInterval(30 * time.Second)

	options.SetDefaultPublishHandler(func(client mqtt.Client, message mqtt.Message) {
		parts := strings.Split(message.Topic(), "/")
		if len(parts) != 3 || parts[0] != "hatchery" || parts[2] != "telemetry" {
			return
		}
		deviceID := parts[1]
		if deviceID != cfg.DeviceID {
			log.Printf("[MQTT] Telemetri ditolak untuk device_id %q", deviceID)
			return
		}

		endpoint := fmt.Sprintf("http://127.0.0.1:%s/api/device/telemetry", cfg.AppPort)
		request, err := http.NewRequestWithContext(ctx, http.MethodPost, endpoint, bytes.NewReader(message.Payload()))
		if err != nil {
			log.Printf("[MQTT] Gagal membuat request telemetri: %v", err)
			return
		}
		request.Header.Set("Content-Type", "application/json")
		request.Header.Set("X-Device-Key", cfg.DeviceAPIKey)

		response, err := httpClient.Do(request)
		if err != nil {
			log.Printf("[MQTT] Gagal meneruskan telemetri device %q ke API: %v", deviceID, err)
			return
		}
		defer response.Body.Close()

		body, err := io.ReadAll(io.LimitReader(response.Body, 16*1024))
		if err != nil {
			log.Printf("[MQTT] Gagal membaca balasan API untuk device %q: %v", deviceID, err)
			return
		}
		if response.StatusCode < http.StatusOK || response.StatusCode >= http.StatusMultipleChoices {
			log.Printf("[MQTT] API menolak telemetri device %q (HTTP %d)", deviceID, response.StatusCode)
			return
		}

		topic := "hatchery/" + deviceID + "/response"
		publish := client.Publish(topic, 0, false, body)
		if !publish.WaitTimeout(5 * time.Second) {
			log.Printf("[MQTT] Timeout mengirim balasan ke device %q", deviceID)
		} else if err := publish.Error(); err != nil {
			log.Printf("[MQTT] Gagal mengirim balasan ke device %q: %v", deviceID, err)
		}
	})

	options.SetOnConnectHandler(func(client mqtt.Client) {
		subscribe := client.Subscribe(mqttTelemetryTopic, 0, nil)
		if !subscribe.WaitTimeout(5 * time.Second) {
			log.Printf("[MQTT] Timeout subscribe ke %s", mqttTelemetryTopic)
		} else if err := subscribe.Error(); err != nil {
			log.Printf("[MQTT] Gagal subscribe ke %s: %v", mqttTelemetryTopic, err)
		} else {
			log.Printf("[MQTT] Terhubung ke broker; subscribe %s", mqttTelemetryTopic)
		}
	})
	options.SetConnectionLostHandler(func(_ mqtt.Client, err error) {
		log.Printf("[MQTT] Koneksi ke broker terputus: %v", err)
	})

	client := mqtt.NewClient(options)
	connect := client.Connect()
	go func() {
		if !connect.WaitTimeout(15 * time.Second) {
			log.Printf("[MQTT] Koneksi awal ke broker masih dicoba ulang di latar belakang")
		} else if err := connect.Error(); err != nil {
			log.Printf("[MQTT] Koneksi awal ke broker gagal: %v", err)
		}
	}()
	go func() {
		<-ctx.Done()
		if client.IsConnected() {
			client.Disconnect(250)
		}
	}()
	return nil
}
