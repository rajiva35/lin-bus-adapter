// SPDX-License-Identifier: GPL-3.0-only
// SPDX-FileCopyrightText: Copyright 2026 Rajiva Stevenson - https://github.com/rajiva35/lin-bus-adapter
// GNU GPL v3 with additional terms (section 7); see LICENSE and README.md
// NO WARRANTY - use at your own risk (disclaimer in LIN_BUS_ADAPTER.md)

#include "github_asset.h"
#include "lba_text.h"

namespace lin_bus_adapter {

namespace {
bool is_digit(char c) { return c >= '0' && c <= '9'; }
}  // namespace

// ---------------------------------------------------------------- Streaming-Parser
void GithubAssetFinder::begin_container(bool array) {
  // Gehört dieser Container zu "assets" auf oberster Ebene? (Wert des Schlüssels "assets" im äußersten Objekt)
  const bool is_assets = array && depth_ == 1 && !is_array_[1] && key_[1] == "assets";
  depth_++;
  if (depth_ < kMaxDepth) {
    is_array_[depth_] = array;
    expect_key_[depth_] = !array;
    key_[depth_].clear();
  }
  if (is_assets) {
    in_assets_ = true;
    assets_seen_ = true;
  }
  if (at_asset_object()) {
    has_id_ = has_name_ = name_match_ = false;
    cand_id_ = 0;
  }
}

void GithubAssetFinder::end_container() {
  if (depth_ <= 0)
    return;
  if (at_asset_object()) {
    asset_count_++;
    if (!found_ && has_id_ && has_name_ && name_match_) {
      found_ = true;
      id_ = cand_id_;
    }
  }
  if (in_assets_ && depth_ == 2)
    in_assets_ = false;
  depth_--;
}

void GithubAssetFinder::end_string() {
  in_string_ = false;
  if (depth_ <= 0 || depth_ >= kMaxDepth)
    return;
  if (string_is_key_) {
    key_[depth_] = str_;
    return;
  }
  if (at_asset_object() && key_[3] == "name") {
    has_name_ = true;
    name_match_ = (str_ == name_);
  }
}

void GithubAssetFinder::end_number() {
  in_number_ = false;
  if (depth_ == 3 && at_asset_object() && key_[3] == "id" && num_ok_ && num_digits_ > 0) {
    has_id_ = true;
    cand_id_ = num_;
  }
}

void GithubAssetFinder::feed_char(char c) {
  if (in_string_) {
    if (escape_) {
      escape_ = false;
      if (collect_ && str_.size() < 256)
        str_ += c;
    } else if (c == '\\') {
      escape_ = true;
    } else if (c == '"') {
      end_string();
    } else if (collect_ && str_.size() < 256) {
      str_ += c;
    }
    return;
  }
  if (in_number_) {
    if (is_digit(c)) {
      if (num_digits_ < 19) {  // uint64 reicht für 19 Ziffern; mehr gilt als ungültig
        num_ = num_ * 10 + (uint64_t) (c - '0');
        num_digits_++;
      } else {
        num_ok_ = false;
      }
      return;
    }
    if (c == '.' || c == 'e' || c == 'E' || c == '+' || c == '-') {  // keine ganze Zahl
      num_ok_ = false;
      return;
    }
    end_number();  // Zahlenende: das Zeichen wird unten als Trenner ausgewertet
  }
  switch (c) {
    case '"':
      in_string_ = true;
      escape_ = false;
      str_.clear();
      string_is_key_ = depth_ > 0 && depth_ < kMaxDepth && !is_array_[depth_] && expect_key_[depth_];
      collect_ = string_is_key_ || (at_asset_object() && key_[3] == "name");
      break;
    case '{':
      begin_container(false);
      break;
    case '[':
      begin_container(true);
      break;
    case '}':
    case ']':
      end_container();
      break;
    case ':':
      if (depth_ > 0 && depth_ < kMaxDepth)
        expect_key_[depth_] = false;
      break;
    case ',':
      if (depth_ > 0 && depth_ < kMaxDepth && !is_array_[depth_])
        expect_key_[depth_] = true;
      break;
    default:
      if (is_digit(c) || c == '-') {
        in_number_ = true;
        num_ok_ = (c != '-');
        num_ = is_digit(c) ? (uint64_t) (c - '0') : 0;
        num_digits_ = is_digit(c) ? 1 : 0;
      }  // true/false/null und Leerraum: ohne Bedeutung
      break;
  }
}

void GithubAssetFinder::feed(const char *data, size_t len) {
  for (size_t i = 0; i < len; i++)
    feed_char(data[i]);
}

// ---------------------------------------------------------------- Validierung
bool github_repo_valid(const std::string &repo) {
  const size_t slash = repo.find('/');
  if (slash == std::string::npos || slash == 0 || slash + 1 >= repo.size() || repo.find('/', slash + 1) != std::string::npos)
    return false;
  for (char c : repo) {
    if (c == '/')
      continue;
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || is_digit(c) || c == '.' || c == '_' || c == '-'))
      return false;
  }
  return true;
}

bool github_asset_name_valid(const std::string &name) {
  if (name.empty() || name.size() > 128)
    return false;
  for (char c : name)
    if (c == '/' || c == '\\' || c == '?' || c == '#' || c == '%' || c < 0x21 || c > 0x7E)
      return false;
  return true;
}

bool github_token_valid(const std::string &token) {
  if (token.empty() || token.size() > 255)
    return false;
  for (char c : token)
    if (c < 0x21 || c > 0x7E)  // Leerzeichen, Zeilenumbruch und Steuerzeichen würden den Header zerstören
      return false;
  return true;
}

bool github_location_valid(const std::string &location) {
  static const char kHttps[] = "https://";
  if (location.size() <= sizeof(kHttps) - 1 || location.size() > 4096 || location.compare(0, sizeof(kHttps) - 1, kHttps) != 0)
    return false;
  for (char c : location)
    if (c < 0x21 || c > 0x7E)
      return false;
  return true;
}

std::string ota_asset_name(const std::string &prefix, const std::string &lang_code) {
  if (prefix.empty() || lang_code.empty())
    return "";
  return prefix + "-" + lang_code + ".bin";
}

std::string github_latest_url(const std::string &repo) { return "https://api.github.com/repos/" + repo + "/releases/latest"; }

std::string github_asset_api_url(const std::string &repo, uint64_t asset_id) {
  return "https://api.github.com/repos/" + repo + "/releases/assets/" + std::to_string(asset_id);
}

std::string github_public_download_url(const std::string &repo, const std::string &asset) {
  return "https://github.com/" + repo + "/releases/latest/download/" + asset;
}

OtaToken pick_ota_token(const std::string &cfg_token, const std::string &menuconfig_token) {
  OtaToken t;
  if (!cfg_token.empty()) {
    t.value = cfg_token;
    t.origin = "cfg";
  } else if (!menuconfig_token.empty()) {
    t.value = menuconfig_token;
    t.origin = "menuconfig";
  }
  return t;
}

GithubOtaSource choose_ota_source(const std::string &token, const std::string &ota_url, const std::string &repo, const std::string &asset) {
  GithubOtaSource s;
  if (!token.empty()) {  // Token gesetzt: GitHub-API-Weg
    s.github = true;
    if (!github_token_valid(token))
      s.error = LBA_T_GH_TOKEN_CHARS;
    else if (!github_repo_valid(repo))
      s.error = LBA_T_GH_REPO_INVALID;
    else if (!github_asset_name_valid(asset))
      s.error = LBA_T_GH_ASSET_INVALID;
    return s;
  }
  if (!ota_url.empty()) {  // ohne Token: direkter Link, auch außerhalb von GitHub
    s.url = ota_url;
    return s;
  }
  if (!github_repo_valid(repo) || !github_asset_name_valid(asset)) {
    s.error = LBA_T_GH_NO_SOURCE;
    return s;
  }
  s.url = github_public_download_url(repo, asset);
  return s;
}

std::string github_status_message(int status) {
  switch (status) {
    case 401: return LBA_T_GH_401;
    case 403: return LBA_T_GH_403;
    case 404: return LBA_T_GH_404;
    case 429: return LBA_T_GH_429;
    default: return LBA_T_GH_UNEXPECTED + std::to_string(status);
  }
}

}  // namespace lin_bus_adapter
