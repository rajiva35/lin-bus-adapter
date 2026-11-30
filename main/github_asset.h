// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#pragma once
// OTA-Quelle GitHub: reine Logik ohne ESP-IDF (host-testbar). Die HTTP-Aufrufe stehen in github_resolve.cpp.
//
// Ablauf bei gesetztem Token (privates Repository):
//   1. GET  https://api.github.com/repos/<owner>/<repo>/releases/latest       (Authorization: Bearer <Token>)
//   2. In "assets" das Objekt mit "name" == <Asset-Name> suchen, dessen "id" lesen        -> GithubAssetFinder
//   3. GET  https://api.github.com/repos/<owner>/<repo>/releases/assets/<id>  (Accept: application/octet-stream, Bearer)
//      Antwort 302 mit "Location" (vorsignierte Download-URL bei GitHubs Speicherdienst). Dem Redirect wird NICHT automatisch gefolgt:
//      der Authorization-Header geht nie an den Speicherdienst (der lehnt ihn ab, "Only one auth mechanism allowed").
//   4. Den eigentlichen Download (esp_https_ota) mit der Location-URL, ohne Authorization-Header.
// Ohne Token: direkter Download-Link wie bisher (LBA_OTA_URL, leer = https://github.com/<repo>/releases/latest/download/<asset>).
#include <cstddef>
#include <cstdint>
#include <string>

namespace lin_bus_adapter {

// Liest die JSON-Antwort von releases/latest Stück für Stück (beliebig zerteilt, ohne die Antwort zu puffern) und liefert die "id" des
// Assets mit dem gesuchten Namen. Es zählen nur die Felder "name" und "id" direkt im Asset-Objekt (assets[*]), nicht verschachtelte
// wie uploader.id und nicht Felder auf anderer Ebene.
class GithubAssetFinder {
 public:
  explicit GithubAssetFinder(std::string asset_name) : name_(std::move(asset_name)) {}
  void feed(const char *data, size_t len);
  bool found() const { return found_; }
  uint64_t asset_id() const { return id_; }
  bool assets_seen() const { return assets_seen_; }  // "assets" (Array auf oberster Ebene) kam vor
  size_t asset_count() const { return asset_count_; }

 private:
  static constexpr int kMaxDepth = 8;  // tiefer verschachtelte Ebenen werden nur gezählt, nicht ausgewertet
  void feed_char(char c);
  void begin_container(bool array);
  void end_container();
  void end_string();
  void end_number();
  bool at_asset_object() const { return in_assets_ && depth_ == 3 && !is_array_[3]; }

  std::string name_;
  bool found_{false};
  uint64_t id_{0};
  bool assets_seen_{false};
  size_t asset_count_{0};

  int depth_{0};
  bool is_array_[kMaxDepth]{};
  bool expect_key_[kMaxDepth]{};
  std::string key_[kMaxDepth];
  bool in_assets_{false};

  bool in_string_{false};
  bool string_is_key_{false};
  bool escape_{false};
  bool collect_{false};  // der Inhalt des Strings wird gebraucht
  std::string str_;
  bool in_number_{false};
  bool num_ok_{true};
  uint64_t num_{0};
  size_t num_digits_{0};

  // Kandidat: das Asset-Objekt, in dem wir gerade sind
  bool has_id_{false}, has_name_{false}, name_match_{false};
  uint64_t cand_id_{0};
};

// Welches Token gilt: ein per cfg gesetztes (ota.token, optional im NVS gespeichert) gewinnt, sonst der Standard aus menuconfig
// (LBA_GITHUB_OTA_TOKEN, nur im Image, nie im NVS). origin: "cfg", "menuconfig" oder "" (kein Token).
struct OtaToken {
  std::string value;
  const char *origin{""};
};
OtaToken pick_ota_token(const std::string &cfg_token, const std::string &menuconfig_token);

struct GithubOtaSource {
  bool github{false};   // true: GitHub-API-Weg mit Token; false: direkter Download von url
  std::string url;      // nur bei github == false
  std::string error;    // nicht leer: Konfiguration unbrauchbar
};

// Wählt die Quelle: Token gesetzt -> GitHub-API (repo und asset müssen gültig sein); sonst direkter Link (ota_url, leer = abgeleiteter
// GitHub-Link aus repo/asset).
GithubOtaSource choose_ota_source(const std::string &token, const std::string &ota_url, const std::string &repo, const std::string &asset);

bool github_repo_valid(const std::string &repo);          // "owner/name", erlaubt: Buchstaben, Ziffern, '.', '_', '-'
// Name des Release-Assets dieser Firmware: <Präfix>-<Sprachcode>.bin (z. B. lin_bus_adapter-en.bin). Jedes Gerät lädt das Image in seiner
// eigenen Sprache. Leerer Präfix oder Code ergibt "" (wird von choose_ota_source() als ungültig abgelehnt).
std::string ota_asset_name(const std::string &prefix, const std::string &lang_code);
bool github_asset_name_valid(const std::string &name);    // kein '/', keine Steuer-/Leerzeichen
bool github_token_valid(const std::string &token);        // sichtbare ASCII-Zeichen ohne Leerzeichen (kein Zeilenumbruch im Header)
bool github_location_valid(const std::string &location);  // https://, keine Steuerzeichen, höchstens 4096 Zeichen

std::string github_latest_url(const std::string &repo);
std::string github_asset_api_url(const std::string &repo, uint64_t asset_id);
std::string github_public_download_url(const std::string &repo, const std::string &asset);

// Kurzer deutscher Text für einen HTTP-Status der GitHub-API (ohne das Token zu nennen).
std::string github_status_message(int status);

}  // namespace lin_bus_adapter
