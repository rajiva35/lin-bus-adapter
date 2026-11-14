#include "github_resolve.h"

#include <cstring>
#include <strings.h>

#include "esp_crt_bundle.h"
#include "esp_err.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "sdkconfig.h"

#include "github_asset.h"

namespace lin_bus_adapter {

static const char *const TAG = "lba_github";

namespace {

struct Ctx {
  GithubAssetFinder *finder{nullptr};  // nur bei der Metadaten-Anfrage
  std::string location;                // nur bei der Asset-Anfrage
  size_t body_bytes{0};
};

esp_err_t on_event(esp_http_client_event_t *evt) {
  Ctx *c = static_cast<Ctx *>(evt->user_data);
  if (c == nullptr)
    return ESP_OK;
  switch (evt->event_id) {
    case HTTP_EVENT_ON_HEADER:
      if (evt->header_key != nullptr && evt->header_value != nullptr && strcasecmp(evt->header_key, "Location") == 0)
        c->location = evt->header_value;
      break;
    case HTTP_EVENT_ON_DATA:
      // Der Parser bekommt jede Antwort; ausgewertet wird sein Ergebnis nur bei Status 200 (Fehlerantworten sind kurze JSON-Meldungen)
      if (c->finder != nullptr && evt->data != nullptr && evt->data_len > 0) {
        c->body_bytes += (size_t) evt->data_len;
        c->finder->feed(static_cast<const char *>(evt->data), (size_t) evt->data_len);
      }
      break;
    default:
      break;
  }
  return ESP_OK;
}

// Eine GET-Anfrage an die GitHub-API. Dem Redirect wird nicht gefolgt. Rückgabe: HTTP-Status, 0 bei Transportfehler (*err gefüllt).
int api_get(const std::string &url, const std::string &token, const char *accept, Ctx *ctx, std::string *err) {
  esp_http_client_config_t cfg = {};
  cfg.url = url.c_str();
  cfg.event_handler = on_event;
  cfg.user_data = ctx;
  cfg.timeout_ms = CONFIG_LBA_OTA_HTTP_TIMEOUT_MS;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.disable_auto_redirect = true;  // Authorization darf nie an den Speicherdienst weitergehen
  cfg.buffer_size = 2048;            // die Location-Antwort enthält eine lange vorsignierte URL
  cfg.buffer_size_tx = 1024;
  esp_http_client_handle_t client = esp_http_client_init(&cfg);
  if (client == nullptr) {
    *err = "HTTP-Client konnte nicht erzeugt werden";
    return 0;
  }
  std::string bearer = "Bearer " + token;
  esp_http_client_set_header(client, "Authorization", bearer.c_str());
  esp_http_client_set_header(client, "Accept", accept);
  esp_http_client_set_header(client, "User-Agent", "ESP32-OTA");
  esp_http_client_set_header(client, "X-GitHub-Api-Version", "2022-11-28");
  const esp_err_t res = esp_http_client_perform(client);
  const int status = esp_http_client_get_status_code(client);
  esp_http_client_cleanup(client);
  bearer.assign(bearer.size(), '\0');  // Kopie des Tokens nicht im Speicher liegen lassen
  if (res != ESP_OK) {
    *err = std::string("GitHub nicht erreichbar: ") + esp_err_to_name(res);
    return 0;
  }
  return status;
}

}  // namespace

bool github_resolve_asset_url(const std::string &token, const std::string &repo, const std::string &asset_name, std::string *final_url,
                              std::string *error) {
  // 1. Metadaten des neuesten Releases, Asset-ID suchen
  GithubAssetFinder finder(asset_name);
  Ctx meta;
  meta.finder = &finder;
  int status = api_get(github_latest_url(repo), token, "application/vnd.github+json", &meta, error);
  if (status == 0)
    return false;
  if (status != 200) {
    *error = github_status_message(status);
    return false;
  }
  if (!finder.found()) {
    *error = finder.assets_seen() ? "Release enthält kein Asset '" + asset_name + "' (" + std::to_string(finder.asset_count()) + " Assets)"
                                  : "Antwort der GitHub-API unverständlich";
    return false;
  }
  ESP_LOGI(TAG, "Asset '%s' hat die ID %llu (%u Byte Metadaten)", asset_name.c_str(), (unsigned long long) finder.asset_id(),
           (unsigned) meta.body_bytes);

  // 2. Asset anfordern: GitHub antwortet mit einem Redirect auf eine vorsignierte URL
  Ctx dl;
  status = api_get(github_asset_api_url(repo, finder.asset_id()), token, "application/octet-stream", &dl, error);
  if (status == 0)
    return false;
  if (status != 301 && status != 302 && status != 303 && status != 307 && status != 308) {
    *error = status == 200 ? std::string("GitHub: kein Redirect auf die Download-URL (200)") : github_status_message(status);
    return false;
  }
  if (!github_location_valid(dl.location)) {
    *error = "GitHub: Redirect-Ziel ungültig oder nicht https";
    return false;
  }
  *final_url = dl.location;
  return true;
}

}  // namespace lin_bus_adapter
