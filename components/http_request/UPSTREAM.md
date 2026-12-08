# ESPHome HTTP component

Source: ESPHome 2026.10.1, original combined GPL-3.0/MIT license retained.

Local changes:
- ota/ota_http_request.cpp: end the container on a non-200 OTA response.
- http_request_idf.h/.cpp and new http_deadline.h: absolute post-connect budget
  armed before request headers, stopped before SDK socket cleanup; RAII cleanup,
  negative header-length rejection and bounded body reads.

Other files are unchanged upstream sources. Update the pinned component as one
versioned unit. The shared deadline is also used by the local AHA HTTP worker.
