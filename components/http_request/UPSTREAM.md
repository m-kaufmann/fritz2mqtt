# ESPHome HTTP component

Source: ESPHome 2026.10.1, GPL-3.0.
Local change in ota/ota_http_request.cpp: call container->end() before
returning OTA_CONNECTION_ERROR for a non-200 response.
All other files are copied unchanged. Update this component as one versioned
unit when changing the pinned ESPHome version.
