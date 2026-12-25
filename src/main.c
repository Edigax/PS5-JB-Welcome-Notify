/*
 * PS5-JB-Welcome-Notify
 * Displays a sequenced pair of Downloads-style PS5 toast notifications
 * greeting the active local user after jailbreak.
 */

#include <dirent.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "dds_png.h"
#include "notify.h"
#include "profile_icon.h"

/**
 * Resolve the currently signed-in PS5 foreground (or initial) user ID,
 * 64-bit NpAccountId (when available), and display name via libSceUserService.
 */
static void resolve_active_user(int *out_user_id, uint64_t *out_account_id,
                                char *out_name, size_t name_cap) {
    int user_id = SCE_NOTIFICATION_LOCAL_USER_ID_SYSTEM;
    uint64_t account_id = 0;
    int prio = 700;
    int init_rc = sceUserServiceInitialize(&prio);
    int resolved = 0;

    if (sceUserServiceGetForegroundUser(&user_id) == 0 && user_id > 0) {
        resolved = 1;
    } else if (sceUserServiceGetInitialUser(&user_id) == 0 && user_id > 0) {
        resolved = 1;
    }

    if (resolved) {
        memset(out_name, 0, name_cap);
        if (sceUserServiceGetUserName(user_id, out_name, name_cap) != 0 || out_name[0] == '\0') {
            snprintf(out_name, name_cap, "User");
        }
        if (sceUserServiceGetNpAccountId(user_id, &account_id) != 0 || account_id == 0) {
            sceUserServiceGetNpOfflineAccountId(user_id, &account_id);
        }
        *out_user_id = user_id;
        *out_account_id = account_id;
    } else {
        *out_user_id = SCE_NOTIFICATION_LOCAL_USER_ID_SYSTEM;
        *out_account_id = 0;
        snprintf(out_name, name_cap, "User");
    }

    if (init_rc == 0) {
        sceUserServiceTerminate();
    }
}

static int stage_writable_path(const char *filename, char *out_path, size_t cap,
                               FILE **out_fp) {
    static const char *const dirs[] = { "/user/data", "/data" };
    for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
        snprintf(out_path, cap, "%s/%s", dirs[i], filename);
        FILE *fp = fopen(out_path, "wb");
        if (fp != NULL) {
            *out_fp = fp;
            return 1;
        }
    }
    return 0;
}

static int copy_png_to_staging(const char *src_path, char *out_path, size_t cap) {
    FILE *src = fopen(src_path, "rb");
    FILE *dst = NULL;
    uint8_t buf[4096];
    size_t n;
    int ok = 1;

    if (!src) {
        return 0;
    }
    if (!stage_writable_path("ps5jb_profile.png", out_path, cap, &dst)) {
        fclose(src);
        return 0;
    }

    while ((n = fread(buf, 1, sizeof(buf), src)) > 0) {
        if (fwrite(buf, 1, n, dst) != n) {
            ok = 0;
            break;
        }
    }
    fclose(dst);
    fclose(src);
    return (ok && access(out_path, R_OK) == 0) ? 1 : 0;
}

static int stage_dds_to_png(const char *dds_path, char *out_path, size_t cap) {
    static const char *const targets[] = {
        "/user/data/ps5jb_profile.png",
        "/data/ps5jb_profile.png"
    };
    for (size_t i = 0; i < sizeof(targets) / sizeof(targets[0]); i++) {
        if (dds_convert_file_to_png(dds_path, targets[i]) == 0 &&
            access(targets[i], R_OK) == 0) {
            snprintf(out_path, cap, "%s", targets[i]);
            return 1;
        }
    }
    return 0;
}

static int check_avatar_dir(const char *dir_path, char *out_path, size_t cap) {
    static const char *const png_names[] = {
        "avatar.png",
        "avatar440.png",
        "avatar260.png",
        "avatar128.png"
    };
    static const char *const dds_names[] = {
        "avatar260.dds",
        "avatar440.dds",
        "avatar128.dds",
        "avatar64.dds"
    };
    char candidate[320];

    for (size_t i = 0; i < sizeof(png_names) / sizeof(png_names[0]); i++) {
        snprintf(candidate, sizeof(candidate), "%s/%s", dir_path, png_names[i]);
        if (access(candidate, R_OK) == 0 &&
            copy_png_to_staging(candidate, out_path, cap)) {
            return 1;
        }
    }

    for (size_t i = 0; i < sizeof(dds_names) / sizeof(dds_names[0]); i++) {
        snprintf(candidate, sizeof(candidate), "%s/%s", dir_path, dds_names[i]);
        if (access(candidate, R_OK) == 0 &&
            stage_dds_to_png(candidate, out_path, cap)) {
            return 1;
        }
    }

    return 0;
}

/**
 * Probe cached PS5 profile pictures by 64-bit NpAccountId, 32-bit local
 * userId, and directory scan, converting DDS textures to PNG into /user/data.
 */
static int resolve_user_avatar(int user_id, uint64_t account_id,
                               char *out_path, size_t cap) {
    static const char *const acct_formats[] = {
        "/system_data/priv/cache/profile/0x%016" PRIX64,
        "/system_data/priv/cache/profile/0x%016" PRIx64,
        "/system_data/priv/cache/profile/%016" PRIX64,
        "/system_data/priv/cache/profile/%016" PRIx64,
        "/system_data/priv/cache/profile/0x%" PRIX64,
        "/system_data/priv/cache/profile/0x%" PRIx64,
        "/system_data/priv/cache/profile/%" PRIX64,
        "/system_data/priv/cache/profile/%" PRIx64
    };
    static const char *const uid_formats[] = {
        "/system_data/priv/cache/profile/0x%08X",
        "/system_data/priv/cache/profile/0x%08x",
        "/system_data/priv/cache/profile/%08X",
        "/system_data/priv/cache/profile/%08x",
        "/user/home/%08x",
        "/user/home/%08X"
    };
    char candidate_dir[256];
    DIR *dir;

    if (account_id != 0) {
        for (size_t i = 0; i < sizeof(acct_formats) / sizeof(acct_formats[0]); i++) {
            snprintf(candidate_dir, sizeof(candidate_dir), acct_formats[i], account_id);
            if (check_avatar_dir(candidate_dir, out_path, cap)) {
                return 1;
            }
        }
    }

    if (user_id > 0 && user_id != SCE_NOTIFICATION_LOCAL_USER_ID_SYSTEM) {
        for (size_t i = 0; i < sizeof(uid_formats) / sizeof(uid_formats[0]); i++) {
            snprintf(candidate_dir, sizeof(candidate_dir), uid_formats[i], (unsigned int)user_id);
            if (check_avatar_dir(candidate_dir, out_path, cap)) {
                return 1;
            }
        }
    }

    dir = opendir("/system_data/priv/cache/profile");
    if (dir != NULL) {
        struct dirent *entry;
        while ((entry = readdir(dir)) != NULL) {
            if (entry->d_name[0] == '.') {
                continue;
            }
            snprintf(candidate_dir, sizeof(candidate_dir),
                     "/system_data/priv/cache/profile/%s", entry->d_name);
            if (check_avatar_dir(candidate_dir, out_path, cap)) {
                closedir(dir);
                return 1;
            }
        }
        closedir(dir);
    }

    return 0;
}

/**
 * Stage the embedded rounded-corner smiling profile icon PNG to writable PS5
 * storage as a clean fallback when no profile avatar exists on disk.
 */
static int write_fallback_profile_icon(char *out_path, size_t cap) {
    FILE *fp = NULL;
    if (!stage_writable_path("ps5jb_welcome_icon.png", out_path, cap, &fp)) {
        return 0;
    }
    size_t written = fwrite(kDefaultProfileIconPng, 1,
                            sizeof(kDefaultProfileIconPng), fp);
    fclose(fp);
    return (written == sizeof(kDefaultProfileIconPng) && access(out_path, R_OK) == 0) ? 1 : 0;
}

static void json_escape(const char *src, char *dst, size_t cap) {
    size_t di = 0;
    if (cap == 0) {
        return;
    }

    for (size_t si = 0; src[si] != '\0' && di + 2 < cap; si++) {
        unsigned char c = (unsigned char)src[si];
        if (c == '"' || c == '\\') {
            if (di + 3 >= cap) break;
            dst[di++] = '\\';
            dst[di++] = (char)c;
        } else if (c < 0x20) {
            if (di + 2 >= cap) break;
            dst[di++] = ' ';
        } else {
            dst[di++] = (char)c;
        }
    }
    dst[di] = '\0';
}

static void format_utc_iso8601(char *buf, size_t cap) {
    time_t now = time(NULL);
    struct tm utc_tm;
    if (gmtime_r(&now, &utc_tm) != NULL) {
        snprintf(buf, cap, "%04d-%02d-%02dT%02d:%02d:%02d.000Z",
                 utc_tm.tm_year + 1900, utc_tm.tm_mon + 1, utc_tm.tm_mday,
                 utc_tm.tm_hour, utc_tm.tm_min, utc_tm.tm_sec);
    } else {
        snprintf(buf, cap, "2026-01-01T00:00:00.000Z");
    }
}

static int send_toast(int user_id, const char *icon_path,
                      const char *top_line, const char *bottom_line,
                      const char *notif_id) {
    char esc_top[256];
    char esc_bottom[256];
    char esc_icon[512];
    char timestamp[40];
    char icon_json[640];
    char payload[2560];

    json_escape(top_line, esc_top, sizeof(esc_top));
    json_escape(bottom_line, esc_bottom, sizeof(esc_bottom));
    format_utc_iso8601(timestamp, sizeof(timestamp));

    if (icon_path && icon_path[0] != '\0') {
        json_escape(icon_path, esc_icon, sizeof(esc_icon));
        snprintf(icon_json, sizeof(icon_json),
                 "\"type\": \"Url\", \"parameters\": { \"url\": \"%s\" }",
                 esc_icon);
    } else {
        snprintf(icon_json, sizeof(icon_json),
                 "\"type\": \"Predefined\", \"parameters\": { \"icon\": \"download\" }");
    }

    snprintf(payload, sizeof(payload),
             "{\n"
             "  \"rawData\": {\n"
             "    \"viewTemplateType\": \"InteractiveToastTemplateB\",\n"
             "    \"channelType\": \"Downloads\",\n"
             "    \"useCaseId\": \"IDC\",\n"
             "    \"toastOverwriteType\": \"No\",\n"
             "    \"isImmediate\": true,\n"
             "    \"priority\": 100,\n"
             "    \"viewData\": {\n"
             "      \"icon\": { %s },\n"
             "      \"message\": { \"body\": \"%s\" },\n"
             "      \"subMessage\": { \"body\": \"%s\" },\n"
             "      \"actions\": []\n"
             "    },\n"
             "    \"platformViews\": {\n"
             "      \"previewDisabled\": {\n"
             "        \"viewData\": {\n"
             "          \"icon\": { %s },\n"
             "          \"message\": { \"body\": \"%s\" }\n"
             "        }\n"
             "      }\n"
             "    }\n"
             "  },\n"
             "  \"createdDateTime\": \"%s\",\n"
             "  \"localNotificationId\": \"%s\"\n"
             "}",
             icon_json, esc_bottom, esc_top, icon_json, esc_bottom, timestamp, notif_id);

    return sceNotificationSend(user_id, true, payload);
}

int main(void) {
    int user_id = SCE_NOTIFICATION_LOCAL_USER_ID_SYSTEM;
    uint64_t account_id = 0;
    char username[SCE_USER_SERVICE_MAX_USER_NAME_LENGTH + 1];
    char icon_path[256];
    char welcome_line[96];
    char id1[64];
    char id2[64];
    long ts = (long)time(NULL);
    int has_icon;
    int rc1;
    int rc2;

    resolve_active_user(&user_id, &account_id, username, sizeof(username));
    has_icon = resolve_user_avatar(user_id, account_id, icon_path, sizeof(icon_path));
    if (!has_icon) {
        has_icon = write_fallback_profile_icon(icon_path, sizeof(icon_path));
    }

    snprintf(welcome_line, sizeof(welcome_line), "Welcome, %s!", username);
    snprintf(id1, sizeof(id1), "ps5jb_welcome_1_%ld", ts);
    snprintf(id2, sizeof(id2), "ps5jb_welcome_2_%ld", ts + 1);

    sleep(WELCOME_INITIAL_DELAY_SEC);

    rc1 = send_toast(user_id,
                     has_icon ? icon_path : NULL,
                     "Your PS5 Is Successfully Jailbroken",
                     welcome_line,
                     id1);

    sleep(WELCOME_NOTIFY_DELAY_SEC);

    rc2 = send_toast(SCE_NOTIFICATION_LOCAL_USER_ID_SYSTEM,
                     has_icon ? icon_path : NULL,
                     "PS5 Jailbreak Enabled",
                     "Play Has No Limits Now",
                     id2);

    return (rc1 == 0 && rc2 == 0) ? 0 : 1;
}
