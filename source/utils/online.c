/* Wii U: download a level from RobTop's servers by its ID, with its song.
Downloads levels by ID from RobTop's servers (README: Online levels).

- online_download_level(): POST boomlings.com/database/downloadGJLevel22.php
  (levelID, secret=Wmfd2893gb7, the real game's request; no User-Agent, the
  server's Cloudflare rejects unusual ones), parse the "key:value:..." reply,
  write external_levels/<id>.gmd (the k2/k4/k5/k8/k45 keys level_loading.c
  reads), then the custom song: POST getGJSongInfo.php (songID, secret) ->
  "1~|~id~|~2~|~name~|~...~|~10~|~<url-encoded mp3 url>~|~...", download it to
  saved_songs/<songID>.mp3.
- http_request(): a tiny HTTP/1.0 client over the Wii U's BSD sockets (no
  curl: devkitPro has none installed here). "Connection: close", read to EOF,
  follows up to 4 redirects. https:// tries http:// first (cheap, often
  works), then the system SSL (nsysnet NSSL) with the console's commercial
  root CAs - that part is UNTESTED (wut documents NSSLCreateConnection's
  options/socket arguments as guessed).
- Networking uses the asynchronous Auto Connect API and initializes the
  socket library before the first request.
*/
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <coreinit/dynload.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <nn/ac.h>
#include <nsysnet/_socket.h>
#include <nsysnet/_netdb.h>
#include <nsysnet/nssl.h>
#include "online.h"
#include "level_loading.h"
#include "utils/json_config.h"

#define GD_SERVER "http://www.boomlings.com/database/"
#define GD_SECRET "Wmfd2893gb7"

static bool net_up;
static bool ssl_up;

// the progress hook (online_set_progress) and the current stage's share of
// the whole: overall = base + span * this request's fraction
static OnlineProgressFn progress_cb;
static const char *stage_text = "";
static float stage_base, stage_span = 1.f;
static bool cancelled;

static void set_stage(const char *text, float base, float span) {
    stage_text = text;
    stage_base = base;
    stage_span = span;
}

// false: the player cancelled (B)
static bool report(size_t got, size_t total) {
    if (cancelled) return false;
    if (!progress_cb) return true;
    float frac = total ? (float)got / total : 0.f;
    if (frac > 1.f) frac = 1.f;
    if (!progress_cb(stage_text, (stage_base + stage_span * frac) * 100.f, got, total)) cancelled = true;
    return !cancelled;
}

void online_set_progress(OnlineProgressFn cb) { progress_cb = cb; }
static NSSLContextHandle ssl_ctx = -1;

static bool net_init(void) {
    if (net_up) return true;
    BOOL connected = FALSE;
    if (NNResult_IsSuccess(ACInitialize()) &&
        NNResult_IsSuccess(ACIsApplicationConnected(&connected)) && !connected &&
        NNResult_IsSuccess(ACConnectAsync())) {
        for (int i = 0; i < 20 && !connected; i++) {
            OSSleepTicks(OSMillisecondsToTicks(100));
            if (NNResult_IsFailure(ACIsApplicationConnected(&connected))) break;
        }
    }
    socket_lib_init();
    net_up = true;
    return true;
}

static bool ssl_init(void) {
    if (ssl_up) return ssl_ctx >= 0;
    ssl_up = true;
    // Partial nsysnet implementations may export context helpers without
    // implementing the SSL connection or I/O APIs.
    OSDynLoad_Module module;
    if (OSDynLoad_Acquire("nsysnet", &module) != OS_DYNLOAD_OK) return false;
    static const char *const required[] = {
        "NSSLInit", "NSSLCreateContext", "NSSLAddServerPKI", "NSSLCreateConnection",
        "NSSLWrite", "NSSLRead", "NSSLDestroyConnection",
    };
    bool available = true;
    for (size_t i = 0; i < sizeof(required) / sizeof(required[0]); i++) {
        void *address = NULL;
        if (OSDynLoad_FindExport(module, OS_DYNLOAD_EXPORT_FUNC, required[i], &address) != OS_DYNLOAD_OK || !address) {
            available = false;
            break;
        }
    }
    OSDynLoad_Release(module);
    if (!available) return false;
    if (NSSLInit() < 0) return false;
    ssl_ctx = NSSLCreateContext(0);
    if (ssl_ctx < 0) return false;
    // every commercial root the console has (most sites' chains are newer
    // than the Wii U's store: that's why plain http is tried first)
    for (int id = NSSL_SERVER_CERT_GROUP_COMMERCIAL_FIRST; id <= NSSL_SERVER_CERT_GROUP_COMMERCIAL_LAST; id++)
        NSSLAddServerPKI(ssl_ctx, (NSSLServerCertId)id);
    for (int id = NSSL_SERVER_CERT_GROUP_COMMERCIAL_4096_FIRST; id <= NSSL_SERVER_CERT_GROUP_COMMERCIAL_4096_LAST; id++)
        NSSLAddServerPKI(ssl_ctx, (NSSLServerCertId)id);
    return true;
}

typedef struct { char *data; size_t len, cap; } Buf;

static bool buf_add(Buf *b, const void *p, size_t n) {
    if (b->len + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap * 2 : 65536;
        while (cap < b->len + n + 1) cap *= 2;
        char *d = realloc(b->data, cap);
        if (!d) return false;
        b->data = d;
        b->cap = cap;
    }
    memcpy(b->data + b->len, p, n);
    b->len += n;
    b->data[b->len] = '\0';
    return true;
}

// one request; *location set on a redirect. Returns the HTTP status (or <0)
static int http_once(const char *url, const char *post, Buf *body, char *location, size_t loc_size) {
    bool https = strncmp(url, "https://", 8) == 0;
    const char *h = url + (https ? 8 : 7);
    char host[128];
    size_t hl = strcspn(h, "/:");
    if (hl >= sizeof(host)) return -1;
    memcpy(host, h, hl);
    host[hl] = '\0';
    int port = https ? 443 : 80;
    const char *rest = h + hl;
    if (*rest == ':') { port = atoi(rest + 1); rest += strcspn(rest, "/"); }
    const char *path = *rest ? rest : "/";

    // WUT's gethostbyname wrapper unconditionally reads get_h_errno(),
    // which can return NULL under Cemu. The resolver result is enough here.
    struct hostent *he = RPLWRAP(gethostbyname)(host);
    if (!he || he->h_addrtype != AF_INET || he->h_length != 4 ||
        !he->h_addr_list || !he->h_addr_list[0]) return -2;
    int s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s < 0) return -3;
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(port);
    memcpy(&sa.sin_addr, he->h_addr_list[0], 4);
    if (connect(s, (struct sockaddr *)&sa, sizeof(sa)) < 0) { close(s); return -4; }

    NSSLConnectionHandle ssl = -1;
    if (https) {
        if (!ssl_init()) { close(s); return -5; }
        ssl = NSSLCreateConnection(ssl_ctx, host, strlen(host) + 1, 0, s, 1);
        if (ssl < 0) { close(s); return -6; }
    }

    char req[1024];
    int n = post
        ? snprintf(req, sizeof(req), "POST %s HTTP/1.0\r\nHost: %s\r\nAccept: */*\r\nConnection: close\r\n"
                   "Content-Type: application/x-www-form-urlencoded\r\nContent-Length: %d\r\n\r\n%s",
                   path, host, (int)strlen(post), post)
        : snprintf(req, sizeof(req), "GET %s HTTP/1.0\r\nHost: %s\r\nAccept: */*\r\nConnection: close\r\n\r\n",
                   path, host);
    bool ok = n > 0 && n < (int)sizeof(req);
    if (ok) {
        if (https) { int32_t w = 0; ok = NSSLWrite(ssl, req, n, &w) >= 0 && w == n; }
        else ok = send(s, req, n, 0) == n;
    }

    Buf raw = { 0 };
    char tmp[4096];
    size_t body_at = 0, total = 0;  // where the body starts, its Content-Length
    if (ok && !report(0, 0)) ok = false;
    while (ok) {
        int got;
        if (https) { int32_t r = 0; if (NSSLRead(ssl, tmp, sizeof(tmp), &r) < 0) break; got = r; }
        else got = recv(s, tmp, sizeof(tmp), 0);
        if (got <= 0) break;
        if (!buf_add(&raw, tmp, got)) { ok = false; break; }
        if (!body_at) {
            char *e = strstr(raw.data, "\r\n\r\n");
            if (e) {
                body_at = e + 4 - raw.data;
                for (char *l = raw.data; l < e && (l = strstr(l, "\r\n")) && l < e; l += 2)
                    if (strncasecmp(l + 2, "Content-Length:", 15) == 0) total = strtoul(l + 17, NULL, 10);
            }
        }
        if (!report(body_at ? raw.len - body_at : 0, total)) { ok = false; break; }
    }
    if (cancelled) {
        if (https) NSSLDestroyConnection(ssl);
        close(s);
        free(raw.data);
        return ONLINE_HTTP_CANCELLED;
    }
    if (https) NSSLDestroyConnection(ssl);
    close(s);
    if (!ok || !raw.data) { free(raw.data); return -7; }

    int status = 0;
    sscanf(raw.data, "HTTP/%*s %d", &status);
    char *hdr_end = strstr(raw.data, "\r\n\r\n");
    if (!hdr_end) { free(raw.data); return -8; }
    *hdr_end = '\0';
    if (location) {
        location[0] = '\0';
        for (char *l = raw.data; (l = strstr(l, "\r\n")); l += 2) {
            if (strncasecmp(l + 2, "Location:", 9) == 0) {
                char *v = l + 11;
                while (*v == ' ') v++;
                size_t vl = strcspn(v, "\r\n");
                if (vl < loc_size) { memcpy(location, v, vl); location[vl] = '\0'; }
                break;
            }
        }
    }
    size_t body_size = raw.len - (hdr_end + 4 - raw.data);
    if (status == 200 && total && body_size != total) {
        free(raw.data);
        return -8;
    }
    memmove(raw.data, hdr_end + 4, body_size);
    raw.data[body_size] = '\0';
    raw.len = body_size;
    *body = raw;
    return status;
}

// a request with redirects; https tries http first. Body malloc'ed into *out
static int http_request(const char *url, const char *post, char **out, size_t *out_len) {
    char cur[1024], loc[1024];
    snprintf(cur, sizeof(cur), "%s", url);
    *out = NULL;
    for (int hop = 0; hop < 5; hop++) {
        Buf body = { 0 };
        int st;
        if (strncmp(cur, "https://", 8) == 0) {
            char plain[1024];
            snprintf(plain, sizeof(plain), "http://%s", cur + 8);
            st = http_once(plain, post, &body, loc, sizeof(loc));
            if (st == ONLINE_HTTP_CANCELLED) return st;
            // http answered with a redirect back to https: go straight to ssl
            if (st == 301 || st == 302 || st == 307 || st == 308 || st < 0 || st >= 400) {
                free(body.data);
                body = (Buf){ 0 };
                st = http_once(cur, post, &body, loc, sizeof(loc));
            }
        } else {
            st = http_once(cur, post, &body, loc, sizeof(loc));
        }
        if ((st == 301 || st == 302 || st == 303 || st == 307 || st == 308) && loc[0]) {
            free(body.data);
            snprintf(cur, sizeof(cur), "%s", loc);
            if (st == 303) post = NULL;
            continue;
        }
        if (st == 200 && body.data) { *out = body.data; *out_len = body.len; return 200; }
        if (st == ONLINE_HTTP_CANCELLED) { free(body.data); return st; }
        free(body.data);
        return st;
    }
    return -9;
}

// "1:123:2:Name:4:H4sI...:12:0:35:456..." -> the value of key (until '#')
static const char *robtop_field(const char *data, const char *sep, const char *key, size_t *length) {
    size_t sl = strlen(sep);
    const char *p = data;
    const char *end = strchr(data, '#');
    if (!end) end = data + strlen(data);
    while (p < end) {
        const char *k = p;
        const char *ke = strstr(k, sep);
        if (!ke || ke >= end) return NULL;
        const char *v = ke + sl;
        const char *ve = strstr(v, sep);
        if (!ve || ve > end) ve = end;
        if ((size_t)(ke - k) == strlen(key) && strncmp(k, key, ke - k) == 0) {
            *length = ve - v;
            return v;
        }
        p = ve + (ve < end ? sl : 0);
        if (ve >= end) break;
    }
    return NULL;
}

static bool robtop_value(const char *data, const char *sep, const char *key, char *out, size_t size) {
    size_t length;
    const char *value = robtop_field(data, sep, key, &length);
    if (!value) return false;
    if (out && size) {
        size_t copied = length < size - 1 ? length : size - 1;
        memcpy(out, value, copied);
        out[copied] = '\0';
    }
    return true;
}

int online_search_levels(const char *query, const OnlineSearchFilters *filters, int page,
                         OnlineSearchResult results[ONLINE_SEARCH_PAGE_SIZE],
                         int *count, bool *has_next, int *result_total, int *result_offset) {
    *count = 0;
    *has_next = false;
    *result_total = -1;
    *result_offset = page * ONLINE_SEARCH_PAGE_SIZE;
    if (!net_init()) return ONLINE_NO_NETWORK;

    char encoded[193];
    size_t used = 0;
    for (const unsigned char *p = (const unsigned char *)query;
         *p && used + 3 < sizeof(encoded); p++) {
        if (isalnum(*p) || *p == '-' || *p == '_' || *p == '.') encoded[used++] = *p;
        else used += snprintf(encoded + used, sizeof(encoded) - used, "%%%02X", (unsigned)*p);
    }
    encoded[used] = '\0';
    char diff[12] = "-", length[12] = "-";
    if (filters->difficulty) snprintf(diff, sizeof(diff), "%d", filters->difficulty);
    if (filters->length >= 0) snprintf(length, sizeof(length), "%d", filters->length);

    char post[512];
    snprintf(post, sizeof(post),
             "gameVersion=22&type=%d&str=%s&page=%d&total=0&diff=%s&len=%s"
             "&star=%d&featured=%d&original=%d&song=%d&customSong=%d"
             "&coins=%d&twoPlayer=%d&noStar=%d&secret=" GD_SECRET,
             filters->type, encoded, page, diff, length, filters->rated, filters->featured,
             filters->original, filters->song, filters->custom_song,
             filters->coins, filters->two_player, filters->no_star);

    char *reply = NULL;
    size_t size;
    cancelled = false;
    int status = http_request(GD_SERVER "getGJLevels21.php", post, &reply, &size);
    if (status != 200 || !reply) {
        free(reply);
        return ONLINE_SERVER_ERROR;
    }
    if (strcmp(reply, "-1") == 0 || strncmp(reply, "-1\n", 3) == 0 ||
        strncmp(reply, "-1\r", 3) == 0) {
        free(reply);
        return ONLINE_NOT_FOUND;
    }

    char *authors = strchr(reply, '#');
    if (!authors) {
        free(reply);
        return ONLINE_SERVER_ERROR;
    }
    *authors++ = '\0';
    char *songs = strchr(authors, '#');
    char *pagination = songs ? strchr(songs + 1, '#') : NULL;
    if (songs) *songs = '\0';

    char *row_state;
    for (char *row = strtok_r(reply, "|", &row_state);
         row && *count < ONLINE_SEARCH_PAGE_SIZE; row = strtok_r(NULL, "|", &row_state)) {
        char id[16] = "", difficulty[16] = "", demon[8] = "", automatic[8] = "", author_id[16] = "";
        robtop_value(row, ":", "1", id, sizeof(id));
        char *end;
        long value = strtol(id, &end, 10);
        if (*end || value <= 0 || value > 2147483647L) continue;
        OnlineSearchResult *result = &results[(*count)++];
        *result = (OnlineSearchResult){ .id = (int)value, .length = -1, .downloads = "-", .likes = "-" };
        char stars[16] = "", length[16] = "";
        if (robtop_value(row, ":", "15", length, sizeof(length))) result->length = atoi(length);
        if (robtop_value(row, ":", "18", stars, sizeof(stars))) result->stars = atoi(stars);
        char version[8] = "";
        if (robtop_value(row, ":", "13", version, sizeof(version))) result->game_version = atoi(version);
        // "Show 2.2 Levels" off: a level last uploaded with 2.2 may use objects
        // this port doesn't have, so it's left out of the page
        if (!filters->show_22 && result->game_version >= 22) {
            (*count)--;
            continue;
        }
        robtop_value(row, ":", "10", result->downloads, sizeof(result->downloads));
        robtop_value(row, ":", "14", result->likes, sizeof(result->likes));
        snprintf(result->creator, sizeof(result->creator), "Unknown");
        if (!robtop_value(row, ":", "2", result->name, sizeof(result->name)))
            snprintf(result->name, sizeof(result->name), "Unnamed");
        robtop_value(row, ":", "9", difficulty, sizeof(difficulty));
        robtop_value(row, ":", "17", demon, sizeof(demon));
        robtop_value(row, ":", "25", automatic, sizeof(automatic));
        int rating = atoi(difficulty) / 10;
        result->difficulty_face = atoi(demon) ? 258 : atoi(automatic) ? 267 :
            rating >= 1 && rating <= 5 ? 251 + rating : 251;
        robtop_value(row, ":", "6", author_id, sizeof(author_id));
        for (const char *author = authors; *author;) {
            const char *next = strchr(author, '|');
            const char *stop = next ? next : author + strlen(author);
            const char *colon = memchr(author, ':', stop - author);
            if (colon && strlen(author_id) == (size_t)(colon - author) &&
                strncmp(author, author_id, colon - author) == 0) {
                const char *end_name = memchr(colon + 1, ':', stop - colon - 1);
                if (end_name) snprintf(result->creator, sizeof(result->creator),
                                       "%.*s", (int)(end_name - colon - 1), colon + 1);
                break;
            }
            author = next ? next + 1 : stop;
        }
    }

    int total, offset, per_page;
    if (pagination && sscanf(pagination + 1, "%d:%d:%d", &total, &offset, &per_page) == 3 &&
        total >= 0 && offset >= 0 && per_page > 0) {
        *result_total = total;
        *result_offset = offset;
        *has_next = total - (long long)offset > per_page;
    }
    free(reply);
    return *count ? ONLINE_OK : ONLINE_NOT_FOUND;
}

static void url_decode(char *s) {
    char *o = s;
    for (; *s; s++) {
        if (*s == '%' && isxdigit((unsigned char)s[1]) && isxdigit((unsigned char)s[2])) {
            char hx[3] = { s[1], s[2], 0 };
            *o++ = (char)strtol(hx, NULL, 16);
            s += 2;
        } else *o++ = *s;
    }
    *o = '\0';
}

static bool write_file(const char *path, const void *data, size_t len) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, len, f) == len;
    fclose(f);
    return ok;
}

static char *cached_author(int id) {
    char path[256];
    snprintf(path, sizeof(path), DATA_FOLDER "online-author-%d.txt", id);
    return read_file(path, NULL);
}

void online_cache_level_author(int id, const char *name) {
    if (id <= 0 || !name || !*name || strcmp(name, "Unknown") == 0) return;
    char *previous = cached_author(id);
    bool changed = !previous || strcmp(previous, name) != 0;
    free(previous);
    if (!changed) return;
    char path[256];
    snprintf(path, sizeof(path), DATA_FOLDER "online-author-%d.txt", id);
    write_file(path, name, strlen(name));
}

char *online_level_display_author(const char *gmd) {
    char *author = extract_gmd_key(gmd, "kWiiUAuthor", "s");
    if (author && *author) return author;
    free(author);
    author = extract_gmd_key(gmd, "k5", "s");
    if (!author || strcmp(author, "RobTop servers") != 0) return author;
    free(author);
    char *id_text = extract_gmd_key(gmd, "k1", "i");
    int id = id_text ? atoi(id_text) : 0;
    free(id_text);
    return id > 0 ? cached_author(id) : NULL;
}

// the song's name, artist and size (MB), from getGJSongInfo.php: the level
// page shows them before the song is downloaded
static bool fetch_song_info(int song_id, char *name, size_t name_size, char *artist,
                            size_t artist_size, char *mb, size_t mb_size) {
    char post[96], *reply = NULL;
    size_t len = 0;
    snprintf(post, sizeof(post), "songID=%d&secret=" GD_SECRET, song_id);
    int st = http_request(GD_SERVER "getGJSongInfo.php", post, &reply, &len);
    bool ok = st == 200 && reply && reply[0] != '-' &&
              robtop_value(reply, "~|~", "2", name, name_size);
    if (ok) {
        if (!robtop_value(reply, "~|~", "4", artist, artist_size)) artist[0] = '\0';
        if (!robtop_value(reply, "~|~", "5", mb, mb_size)) mb[0] = '\0';
        url_decode(name);
        url_decode(artist);
        // kept in the .gmd: no XML-unsafe characters
        for (char *t[] = { name, artist, mb }, **q = t; q < t + 3; q++)
            for (char *c = *q; *c; c++) if (*c == '<' || *c == '>' || *c == '&') *c = ' ';
    }
    free(reply);
    return ok;
}

// the level's custom song to saved_songs/<id>.mp3 (already there: kept)
static int download_song(int song_id, char *msg, size_t msg_size) {
    char path[256];
    snprintf(path, sizeof(path), USER_SONGS_DIR "/%d.mp3", song_id);
    FILE *f = fopen(path, "rb");
    if (f) { fclose(f); return ONLINE_OK; }

    char post[96], *reply = NULL;
    size_t len = 0;
    snprintf(post, sizeof(post), "songID=%d&secret=" GD_SECRET, song_id);
    set_stage("Getting the song's info...", 0.f, 0.05f);
    int st = http_request(GD_SERVER "getGJSongInfo.php", post, &reply, &len);
    if (st == ONLINE_HTTP_CANCELLED) { snprintf(msg, msg_size, "Song: cancelled"); free(reply); return ONLINE_CANCELLED; }
    if (st != 200 || !reply || reply[0] == '-') {
        snprintf(msg, msg_size, "Song %d: no info (%d)", song_id, st);
        free(reply);
        return ONLINE_SONG_FAILED;
    }
    char url[1024];
    bool have = robtop_value(reply, "~|~", "10", url, sizeof(url));
    free(reply);
    if (!have || !url[0]) {
        snprintf(msg, msg_size, "Song %d: no download link", song_id);
        return ONLINE_SONG_FAILED;
    }
    url_decode(url);
    char *mp3 = NULL;
    set_stage("Downloading the song...", 0.05f, 0.95f);
    st = http_request(url, NULL, &mp3, &len);
    if (st == ONLINE_HTTP_CANCELLED) { snprintf(msg, msg_size, "Song: cancelled"); free(mp3); return ONLINE_CANCELLED; }
    if (st != 200 || !mp3 || len < 1024) {
        if (st == -5) snprintf(msg, msg_size, "Song %d: HTTPS is unavailable.", song_id);
        else snprintf(msg, msg_size, "Song %d: download failed (%d)", song_id, st);
        free(mp3);
        return ONLINE_SONG_FAILED;
    }
    bool ok = write_file(path, mp3, len);
    free(mp3);
    if (!ok) { snprintf(msg, msg_size, "Song %d: couldn't save it", song_id); return ONLINE_SONG_FAILED; }
    return ONLINE_OK;
}

int online_download_level(int id, char *msg, size_t msg_size, bool (*confirm_newer)(void), bool *saved) {
    *saved = false;
    msg[0] = '\0';
    if (!net_init()) { snprintf(msg, msg_size, "No internet connection."); return ONLINE_NO_NETWORK; }

    char post[96], *reply = NULL;
    size_t len = 0;
    snprintf(post, sizeof(post), "levelID=%d&secret=" GD_SECRET, id);
    cancelled = false;
    set_stage("Downloading the level...", 0.f, 0.90f);
    int st = http_request(GD_SERVER "downloadGJLevel22.php", post, &reply, &len);
    if (st == ONLINE_HTTP_CANCELLED) {
        snprintf(msg, msg_size, "Download cancelled.");
        free(reply);
        return ONLINE_CANCELLED;
    }
    if (st != 200 || !reply) {
        if (st == -5) snprintf(msg, msg_size, "The server requires HTTPS, which is unavailable.");
        else snprintf(msg, msg_size, "The server didn't answer (%d).", st);
        free(reply);
        return ONLINE_SERVER_ERROR;
    }
    if (reply[0] == '-' || !strchr(reply, ':')) {
        snprintf(msg, msg_size, "Level %d not found.", id);
        free(reply);
        return ONLINE_NOT_FOUND;
    }

    char name[128] = "Unnamed", official[16] = "0", custom[16] = "0";
    char downloads[16] = "0", likes[16] = "0", stars[16] = "0";
    char length[16] = "-1";
    robtop_value(reply, ":", "2", name, sizeof(name));
    robtop_value(reply, ":", "12", official, sizeof(official));
    robtop_value(reply, ":", "35", custom, sizeof(custom));
    robtop_value(reply, ":", "10", downloads, sizeof(downloads));
    robtop_value(reply, ":", "14", likes, sizeof(likes));
    robtop_value(reply, ":", "18", stars, sizeof(stars));
    robtop_value(reply, ":", "15", length, sizeof(length));
    // the level string: key 4, by far the longest value
    char version[16];
    size_t k4_len;
    const char *k4 = robtop_field(reply, ":", "4", &k4_len);
    if (!k4 || !k4_len) { snprintf(msg, msg_size, "Level %d: no level data.", id); free(reply); return ONLINE_SERVER_ERROR; }
    if (robtop_value(reply, ":", "13", version, sizeof(version)) &&
        atoi(version) >= 22 && (!confirm_newer || !confirm_newer())) {
        snprintf(msg, msg_size, "Download cancelled.");
        free(reply);
        return ONLINE_CANCELLED;
    }

    // the .gmd the custom levels menu reads (XML-unsafe characters in the name dropped)
    for (char *c = name; *c; c++) if (*c == '<' || *c == '>' || *c == '&') *c = ' ';
    char *author = cached_author(id);
    if (!author) {
        char query[16];
        snprintf(query, sizeof(query), "%d", id);
        OnlineSearchFilters filters = { .length = -1 };
        OnlineSearchResult matches[ONLINE_SEARCH_PAGE_SIZE];
        int count, total, offset;
        bool more;
        if (online_search_levels(query, &filters, 0, matches, &count, &more, &total, &offset) == ONLINE_OK &&
            count && matches[0].id == id && strcmp(matches[0].creator, "Unknown") != 0)
            author = strdup(matches[0].creator);
        if (cancelled) {
            free(author);
            free(reply);
            snprintf(msg, msg_size, "Download cancelled.");
            return ONLINE_CANCELLED;
        }
    }
    if (author) for (char *c = author; *c; c++) if (*c == '<' || *c == '>' || *c == '&') *c = ' ';

    // the song isn't downloaded with the level any more (the level page has
    // its box and a Download button, as GD): only its name, artist and size
    char song_name[96] = "", song_artist[64] = "", song_mb[16] = "";
    if (atoi(custom) > 0) {
        set_stage("Getting the song's info...", 0.90f, 0.10f);
        fetch_song_info(atoi(custom), song_name, sizeof(song_name), song_artist,
                        sizeof(song_artist), song_mb, sizeof(song_mb));
    }
    char head[1024];
    int hn = snprintf(head, sizeof(head),
        "<?xml version=\"1.0\"?><plist version=\"1.0\" gjver=\"2.0\"><dict><k>kCEK</k><i>4</i>"
        "<k>k1</k><i>%d</i><k>k2</k><s>%s</s><k>k5</k><s>RobTop servers</s><k>k8</k><i>%s</i>"
        "<k>k45</k><i>%s</i><k>k11</k><i>%ld</i><k>k22</k><i>%ld</i><k>k26</k><i>%ld</i>"
        "<k>kWiiULength</k><i>%ld</i><k>kWiiUAuthor</k><s>%.47s</s>"
        // when it was downloaded: the Saved page lists the newest first
        "<k>kWiiUSavedAt</k><i>%lld</i>"
        "<k>kWiiUSongName</k><s>%s</s><k>kWiiUSongArtist</k><s>%s</s><k>kWiiUSongSize</k><s>%s</s>"
        "<k>k4</k><s>",
        id, name, official, custom, strtol(downloads, NULL, 10), strtol(likes, NULL, 10),
        strtol(stars, NULL, 10), strtol(length, NULL, 10), author ? author : "",
        (long long) time(NULL), song_name, song_artist, song_mb);
    free(author);
    const char *tail = "</s></dict></plist>";
    char path[256];
    snprintf(path, sizeof(path), USER_LEVELS_DIR "/%d.gmd", id);
    FILE *f = hn > 0 && (size_t)hn < sizeof(head) ? fopen(path, "wb") : NULL;
    bool ok = f && fwrite(head, 1, hn, f) == (size_t)hn && fwrite(k4, 1, k4_len, f) == k4_len
              && fwrite(tail, 1, strlen(tail), f) == strlen(tail);
    if (f && fclose(f) != 0) ok = false;
    free(reply);
    if (!ok) { snprintf(msg, msg_size, "Couldn't save %d.gmd.", id); return ONLINE_SAVE_FAILED; }
    *saved = true;
    report(1, 1);
    snprintf(msg, msg_size, "\"%s\" downloaded!", name);
    return ONLINE_OK;
}

int online_download_song(int song_id, char *msg, size_t msg_size) {
    msg[0] = '\0';
    if (!net_init()) { snprintf(msg, msg_size, "No internet connection."); return ONLINE_NO_NETWORK; }
    cancelled = false;
    int r = download_song(song_id, msg, msg_size);
    if (r == ONLINE_OK) {
        report(1, 1);
        snprintf(msg, msg_size, "Song downloaded!");
    }
    return r;
}
