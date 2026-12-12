// Logica pura do historico de varreduras no SD (sem Arduino), testavel no PC.
// Reconhece trajetos do launcher (/geo, cabecalho GEO_LOG_HEADER) e wardriving
// no formato WiGLE (Marauder/Bruce), le lat/lon de cada linha e converte para a tela.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include "geo_source.h"

enum class LogKind { None, GeoTrack, Wigle };

namespace history_detail {
inline bool starts_with(const char* s, const char* prefix) {
    return strncmp(s, prefix, strlen(prefix)) == 0;
}
inline bool starts_with_nocase(const char* s, const char* prefix) {
    for (; *prefix; s++, prefix++)
        if (tolower((unsigned char)*s) != tolower((unsigned char)*prefix)) return false;
    return true;
}
inline bool ends_with_nocase(const char* s, const char* suffix) {
    size_t ls = strlen(s), lx = strlen(suffix);
    return ls >= lx && starts_with_nocase(s + ls - lx, suffix);
}
}  // namespace history_detail

// name pode ser caminho completo; firstLine = primeira linha do arquivo.
inline LogKind history_classify(const char* name, const char* firstLine) {
    using namespace history_detail;
    const char* base = strrchr(name, '/');
    base = base ? base + 1 : name;
    if (!ends_with_nocase(base, ".csv") && !ends_with_nocase(base, ".log")) return LogKind::None;
    // Ghost ESP fica fora do GeoMap (decisao do usuario). Aplica so a .csv: .log segue aceito.
    if (ends_with_nocase(base, ".csv") && !geo_source_accepted(base)) return LogKind::None;
    if (starts_with(firstLine, "utc,lat,lon")) return LogKind::GeoTrack;
    if (starts_with(firstLine, "WigleWifi")) return LogKind::Wigle;
    if (starts_with_nocase(base, "wardrive")) return LogKind::Wigle;
    return LogKind::None;
}

// Copia o campo idx (base 0) de uma linha CSV. Aspas: "a,b" e um campo e "" vira ".
// Falso se a linha tem menos campos.
inline bool csv_field(const char* line, int idx, char* out, size_t n) {
    int field = 0;
    size_t len = 0;
    bool quoted = false;
    for (const char* p = line;; p++) {
        char c = *p;
        bool end = (c == '\0') || (!quoted && (c == '\r' || c == '\n'));
        if (end || (!quoted && c == ',')) {
            if (field == idx) {
                if (n) out[len < n ? len : n - 1] = '\0';
                return true;
            }
            if (end) return false;
            field++;
            len = 0;
            continue;
        }
        if (c == '"') {
            if (quoted && p[1] == '"') { p++; }          // aspas escapadas
            else { quoted = !quoted; continue; }
        }
        if (field == idx && len + 1 < n) out[len++] = *p;
        else if (field == idx) len = n;  // truncado
    }
}

namespace history_detail {
inline bool parse_coord(const char* line, int idx, double limit, double* out) {
    char f[32];
    if (!csv_field(line, idx, f, sizeof(f)) || f[0] == '\0') return false;
    char* end = nullptr;
    double v = strtod(f, &end);
    if (end == f || *end != '\0' || !isfinite(v) || fabs(v) > limit) return false;
    *out = v;
    return true;
}
// RSSI WiGLE plausivel: inteiro em [-127, 0]. Ancora de sanidade para confirmar que o
// deslocamento por virgula no SSID caiu nas colunas certas (o campo nessa posicao ainda
// precisa parecer um RSSI).
inline bool looks_like_rssi(const char* line, int idx) {
    char f[16];
    if (!csv_field(line, idx, f, sizeof(f)) || f[0] == '\0') return false;
    char* end = nullptr;
    long v = strtol(f, &end, 10);
    return end != f && *end == '\0' && v <= 0 && v >= -127;
}
}  // namespace history_detail

// Numero de campos da linha (respeitando aspas).
inline int csv_count(const char* line) {
    int n = 1;
    bool quoted = false;
    for (const char* p = line; *p && (quoted || (*p != '\r' && *p != '\n')); p++) {
        if (*p == '"') quoted = !quoted;  // "" fecha e reabre: nao muda a contagem
        else if (*p == ',' && !quoted) n++;
    }
    return n;
}

// Colunas de lat/lon e numero de campos esperado de cada linha de dados.
// rssi -1 = sem coluna. ssidComma: WiGLE, cuja coluna 1 (SSID) pode ter virgulas sem aspas
// (o Marauder nao coloca aspas), o que desloca as colunas seguintes.
struct HistCols { int lat; int lon; int count; int rssi = -1; bool ssidComma = false; };

// Padrao: trajeto do launcher (GEO_LOG_HEADER) e WiGLE 1.4 (11 colunas, RSSI na 5).
inline HistCols history_default_cols(LogKind kind) {
    if (kind == LogKind::GeoTrack) return {1, 2, 6};
    if (kind == LogKind::Wigle) return {6, 7, 11, 5, true};
    return {-1, -1, 0};
}

// Le as colunas da linha de cabecalho WiGLE ("MAC,...,CurrentLatitude,CurrentLongitude,...").
// Versoes diferentes (1.4, 1.6) mudam a posicao. Falso (cols intacto) se nao achar as duas.
inline bool history_cols_from_header(const char* header, HistCols* cols) {
    int n = csv_count(header);
    int iLat = -1, iLon = -1, iRssi = -1;
    char f[32];
    for (int i = 0; i < n; i++) {
        if (!csv_field(header, i, f, sizeof(f))) break;
        if (strcmp(f, "CurrentLatitude") == 0) iLat = i;
        else if (strcmp(f, "CurrentLongitude") == 0) iLon = i;
        else if (strcmp(f, "RSSI") == 0) iRssi = i;
    }
    if (iLat < 0 || iLon < 0) return false;
    *cols = {iLat, iLon, n, iRssi, true};  // cabecalho "MAC,SSID,...": WiGLE
    return true;
}

constexpr int HIST_MAX_SSID_COMMAS = 3;

// Campos a mais na linha por virgulas sem aspas no SSID: 0 = linha normal; N > 0 = o SSID
// ocupa N+1 campos (so em WiGLE, ate HIST_MAX_SSID_COMMAS); -1 = a linha nao confere
// (cortada, com campos a menos ou a mais por outro motivo).
inline int history_extra(const HistCols& cols, const char* line) {
    int n = csv_count(line);
    if (n == cols.count) return 0;
    if (cols.ssidComma && n > cols.count && n - cols.count <= HIST_MAX_SSID_COMMAS) return n - cols.count;
    return -1;
}

// Indice real de uma coluna da linha: as de depois do SSID (>= 2) deslocam 'extra'.
inline int history_col(int idx, int extra) { return idx >= 2 ? idx + extra : idx; }

// lat/lon da linha. Falso para cabecalho, linha cortada, numero de campos que nao confere
// (veja history_extra), lixo, fora do mundo ou (0,0) (sem fix).
inline bool history_point(const HistCols& cols, const char* line, double* lat, double* lon) {
    if (cols.lat < 0 || cols.lon < 0) return false;
    int ex = history_extra(cols, line);
    if (ex < 0) return false;
    // Linha com campos a mais (ex > 0): so confiamos no deslocamento (virgula sem aspas no
    // SSID) se a coluna de RSSI deslocada ainda parecer um RSSI. Senao os campos extras vieram
    // de outra coluna ou de uma linha corrompida, e lat/lon estariam deslocados para o lugar
    // errado -> descarta em vez de plotar um ponto plausivel porem ERRADO.
    if (ex > 0 && cols.rssi >= 0 &&
        !history_detail::looks_like_rssi(line, history_col(cols.rssi, ex)))
        return false;
    double a, b;
    if (!history_detail::parse_coord(line, history_col(cols.lat, ex), 90.0, &a)) return false;
    if (!history_detail::parse_coord(line, history_col(cols.lon, ex), 180.0, &b)) return false;
    if (a == 0.0 && b == 0.0) return false;
    *lat = a;
    *lon = b;
    return true;
}

// Data (FirstSeen) de uma linha WiGLE, "AAAA-MM-DD HH:MM:SS": compara com strcmp. Falso se nao
// parece data ou se o ano e de relogio nao acertado (antes de 2000).
inline bool wigle_date(const HistCols& cols, const char* line, char out[20]) {
    int ex = history_extra(cols, line);
    if (ex < 0 || !csv_field(line, history_col(3, ex), out, 20)) return false;
    const char* pat = "20dd-dd-dd dd:dd:dd";
    for (int i = 0; i < 19; i++) {
        bool digit = out[i] >= '0' && out[i] <= '9';
        if (pat[i] == 'd' ? !digit : out[i] != pat[i]) return false;
    }
    return true;
}

struct GeoBox {
    double minLat = 0, maxLat = 0, minLon = 0, maxLon = 0;
    bool any = false;
};

inline void box_add(GeoBox& b, double lat, double lon) {
    if (!b.any) {
        b.minLat = b.maxLat = lat;
        b.minLon = b.maxLon = lon;
        b.any = true;
        return;
    }
    if (lat < b.minLat) b.minLat = lat;
    if (lat > b.maxLat) b.maxLat = lat;
    if (lon < b.minLon) b.minLon = lon;
    if (lon > b.maxLon) b.maxLon = lon;
}

// Converte lat/lon para pixel dentro do retangulo, mantendo a proporcao (lon encolhe
// por cos(lat media)) e centralizando. Caixa de um ponto so: centro do retangulo.
inline bool box_to_screen(const GeoBox& b, double lat, double lon, int16_t rx, int16_t ry,
                          int16_t rw, int16_t rh, int16_t* px, int16_t* py) {
    if (!b.any || rw < 1 || rh < 1) return false;
    const double k = M_PI / 180.0;
    double cosMid = cos((b.minLat + b.maxLat) / 2 * k);
    double lonSpan = (b.maxLon - b.minLon) * cosMid;
    double latSpan = b.maxLat - b.minLat;
    double w = rw - 1, h = rh - 1;
    double scale;
    if (lonSpan <= 0 && latSpan <= 0) scale = 0;
    else if (lonSpan <= 0) scale = h / latSpan;
    else if (latSpan <= 0) scale = w / lonSpan;
    else scale = fmin(w / lonSpan, h / latSpan);
    double offX = rx + (w - lonSpan * scale) / 2;
    double offY = ry + (h - latSpan * scale) / 2;
    *px = (int16_t)lround(offX + (lon - b.minLon) * cosMid * scale);
    *py = (int16_t)lround(offY + (b.maxLat - lat) * scale);
    return true;
}

// Ordem da lista: trajetos do launcher primeiro (nome = data, mais novo primeiro),
// depois wardriving (wardrive_10 antes de wardrive_9: nome mais longo primeiro).
inline bool history_before(const char* a, LogKind ka, const char* b, LogKind kb) {
    if (ka != kb) return ka == LogKind::GeoTrack;
    const char* ba = strrchr(a, '/');
    const char* bb = strrchr(b, '/');
    ba = ba ? ba + 1 : a;
    bb = bb ? bb + 1 : b;
    size_t la = strlen(ba), lb = strlen(bb);
    if (la != lb) return la > lb;
    return strcmp(ba, bb) > 0;
}

// Onde gravar um arquivo novo numa lista (E tem .path e .kind) com n de max entradas: n se ha
// vaga; senao, o indice do mais antigo do tipo com mais arquivos, contando o novo (empate: o
// tipo do novo). -1 = o proprio novo e o mais antigo: fica de fora.
template <typename E>
inline int history_slot(const E* list, int n, int max, const char* path, LogKind kind) {
    if (n < max) return n;
    int same = 1, other = 0;
    for (int i = 0; i < n; i++) (list[i].kind == kind ? same : other)++;
    bool loseSame = same >= other;
    int worst = -1;
    const char* worstPath = loseSame ? path : nullptr;
    for (int i = 0; i < n; i++) {
        if ((list[i].kind == kind) != loseSame) continue;
        if (!worstPath || history_before(worstPath, list[i].kind, list[i].path, list[i].kind)) {
            worst = i;
            worstPath = list[i].path;
        }
    }
    return worst;
}
