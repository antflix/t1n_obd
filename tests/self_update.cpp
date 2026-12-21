// Saved Wi-Fi networks and the online-update manifest (no hardware).
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include "wifi_networks.h"
#include "update_manifest.h"

static void networks() {
  using namespace wifinet;
  List l{};
  assert(!valid("", "password1") && !valid("Home", "short") && valid("Cafe", "") && valid("Home", "12345678"));
  assert(remember(l, "Home", "homepass1") && remember(l, "Phone", "phonepass") && l.count == 2);
  assert(!strcmp(l.item[0].ssid, "Phone") && !strcmp(l.item[1].ssid, "Home"));
  // Saving again moves it to the top and replaces the password.
  assert(remember(l, "Home", "newpass12") && l.count == 2 && !strcmp(l.item[0].ssid, "Home") && !strcmp(l.item[0].pass, "newpass12"));
  assert(!remember(l, "Bad", "1234"));
  for (int i = 0; i < 10; i++) { char n[8]; snprintf(n, sizeof(n), "N%d", i); remember(l, n, "12345678"); }
  assert(l.count == Max && !strcmp(l.item[0].ssid, "N9") && find(l, "Home") < 0);  // the oldest fell off
  assert(forget(l, "N9") && l.count == Max - 1 && !strcmp(l.item[0].ssid, "N8") && !forget(l, "N9"));
  assert(l.item[Max - 1].ssid[0] == 0 && l.item[Max - 1].pass[0] == 0);
  List k{}; remember(k, "Home", "homepass1"); remember(k, "Phone", "phonepass");  // Phone first
  const char *ssids[] = {"Neighbour", "Home", "Phone"}; int rssi[] = {-30, -60, -75};
  assert(best(k, ssids, rssi, 3) == find(k, "Home"));
  int tie[] = {-30, -60, -60};
  assert(best(k, ssids, tie, 3) == find(k, "Phone"));  // tie: the newer choice
  const char *none[] = {"Neighbour"}; int r1[] = {-40};
  assert(best(k, none, r1, 1) == -1);
  puts("Saved Wi-Fi networks: order, limit, forget and strongest pick PASS");
}

static const char *SAMPLE =
  "t1n-update 1\nboard p4\nversion 1.10.83-p4-antlink-web-r16\nsize 2951314\n"
  "sha256 0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\n"
  "url https://github.com/antflix/t1n_obd/releases/download/v1.10.83/t1n_obd.bin\n"
  "future-key ignored\nnote First change\nnote Second change\nsig TUVVQ0lRRA==\n";

static void manifest(const char *text) {
  using namespace selfupdate;
  size_t body = 0, sigLen = 0; const char *sig = nullptr;
  assert(split(text, strlen(text), body, sig, sigLen));
  assert(!strncmp(text + body, "sig ", 4) && text[body - 1] == '\n' && sig[sigLen] == '\n');
  Manifest m;
  assert(parse(text, body, m));
  assert(!strcmp(m.board, "p4") && m.size > 1000 && hex64(m.sha256) && !strncmp(m.url, "http", 4) && m.notes >= 1);
}

static void manifestRules() {
  using namespace selfupdate;
  manifest(SAMPLE);
  Manifest m; size_t body, sigLen; const char *sig;
  split(SAMPLE, strlen(SAMPLE), body, sig, sigLen);
  parse(SAMPLE, body, m);
  assert(!strcmp(m.version, "1.10.83-p4-antlink-web-r16") && m.size == 2951314 && m.notes == 2 && !strcmp(m.note[1], "Second change"));
  assert(std::string(sig, sigLen) == "TUVVQ0lRRA==");
  // No signature line, a signature that is not last, or a bad header: refused.
  assert(!split("t1n-update 1\nboard p4\n", 21, body, sig, sigLen));
  std::string text(SAMPLE);
  std::string unsigned_ = text.substr(0, text.find("sig "));
  assert(!split(unsigned_.c_str(), unsigned_.size(), body, sig, sigLen));
  std::string badHeader = "t1n-update 2" + text.substr(12);
  split(badHeader.c_str(), badHeader.size(), body, sig, sigLen);
  assert(!parse(badHeader.c_str(), body, m));
  std::string badHash = text; badHash.replace(badHash.find("sha256 0") + 7, 1, "Z");
  split(badHash.c_str(), badHash.size(), body, sig, sigLen);
  assert(!parse(badHash.c_str(), body, m));
  std::string noUrl = text; noUrl.replace(noUrl.find("url https"), 9, "url ftp:/");
  split(noUrl.c_str(), noUrl.size(), body, sig, sigLen);
  assert(!parse(noUrl.c_str(), body, m));
  // Versions compare by their numbers, not as text.
  assert(newer("1.10.83-p4-antlink-web-r16", "1.10.82-p4-antlink-web-r15"));
  assert(newer("1.11.0-x", "1.10.99-x") && newer("2.0.0", "1.99.99"));
  assert(!newer("1.10.82-p4-antlink-web-r15", "1.10.82-p4-antlink-web-r15") && !newer("1.10.9-x", "1.10.82-x"));
  assert(!newer("garbage", "1.10.82") && !newer("1.10", "1.9.0"));
  puts("Update manifest: signed body split, fields, refusals and version order PASS");
}

int main(int argc, char **argv) {
  networks();
  manifestRules();
  if (argc > 1) {  // a manifest written by scripts/publish_update.py
    FILE *f = fopen(argv[1], "rb"); assert(f);
    static char text[selfupdate::MaxManifest + 1]; size_t n = fread(text, 1, selfupdate::MaxManifest, f); fclose(f); text[n] = 0;
    manifest(text);
    puts("Manifest from scripts/publish_update.py parses PASS");
  }
}
