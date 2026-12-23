#pragma once
#include <string>
#include <utility>
#include <vector>

// Small network helpers for the X3 apps: one GET into a heap string, with a size cap.
namespace appnet {

using Header = std::pair<std::string, std::string>;

bool wifiConnected();
// GET `url` and append the body to `out` (at most `cap` bytes; more is dropped). Returns the HTTP
// status, 0 when no response came back. Checks free heap first: TLS needs about 40 KB.
int getString(const std::string& url, const std::vector<Header>& headers, std::string& out, size_t cap);
// Download a URL to a file on the SD card (any size). True on success.
bool getFile(const std::string& url, const std::string& destPath, const std::vector<Header>& headers);
// Percent-encode a query value.
std::string urlEncode(const std::string& s);
// Decode one JSON string value found after `key` (as "key":"...") into UTF-8 text. Empty when
// absent. Handles \n \t \" \\ \/ and \uXXXX (surrogate pairs included).
std::string jsonString(const std::string& json, const char* key, size_t from = 0);
// Integer value after "key": (or -1).
long jsonInt(const std::string& json, const char* key, size_t from = 0);
// Find the first JSON array string element after `key` ("key":["..."]).
std::string jsonFirstArrayString(const std::string& json, const char* key);

}  // namespace appnet
