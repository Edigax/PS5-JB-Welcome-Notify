/*
 * PS5-JB-Welcome-Notify
 * Displays a sequenced pair of Downloads-style PS5 toast notifications
 * greeting the active local user after jailbreak.
 */

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "notify.h"

/**
 * Resolve the currently signed-in PS5 foreground (or initial) user ID
 * and display name via libSceUserService.
 */
static void resolve_active_user(int *out_user_id, char *out_name, size_t name_cap) {
    int user_id = SCE_NOTIFICATION_LOCAL_USER_ID_SYSTEM;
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
        *out_user_id = user_id;
    } else {
        *out_user_id = SCE_NOTIFICATION_LOCAL_USER_ID_SYSTEM;
        snprintf(out_name, name_cap, "User");
    }

    /* Only terminate UserService if this payload initialized it (0 == success). */
    if (init_rc == 0) {
        sceUserServiceTerminate();
    }
}

/**
 * Probe standard PS5 user avatar cache paths for a readable PNG.
 * Returns 1 and writes out_path when found, 0 otherwise.
 */
static int resolve_user_avatar(int user_id, char *out_path, size_t cap) {
    static const char *const patterns[] = {
        "/system_data/priv/cache/profile/0x%08x/avatar.png",
        "/system_data/priv/cache/profile/%08x/avatar.png",
        "/system_data/priv/cache/profile/0x%08x/avatar260.png",
        "/system_data/priv/cache/profile/%08x/avatar260.png",
        "/user/home/%08x/avatar.png"
    };

    if (user_id <= 0 || user_id == SCE_NOTIFICATION_LOCAL_USER_ID_SYSTEM) {
        return 0;
    }

    for (size_t i = 0; i < sizeof(patterns) / sizeof(patterns[0]); i++) {
        snprintf(out_path, cap, patterns[i], (unsigned int)user_id);
        if (access(out_path, R_OK) == 0) {
            return 1;
        }
    }
    return 0;
}

/**
 * Escape a plain string so it is safe inside a JSON string literal.
 */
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

/**
 * Dispatch a Downloads-style InteractiveToastTemplateB notification via
 * libSceNotification (sceNotificationSend).
 */
static int send_toast(int user_id, const char *avatar_path,
                      const char *top_line, const char *bottom_line,
                      const char *notif_id) {
    char esc_top[256];
    char esc_bottom[256];
    char esc_avatar[512];
    char timestamp[40];
    char icon_json[640];
    char payload[2560];

    json_escape(top_line, esc_top, sizeof(esc_top));
    json_escape(bottom_line, esc_bottom, sizeof(esc_bottom));
    format_utc_iso8601(timestamp, sizeof(timestamp));

    if (avatar_path && avatar_path[0] != '\0') {
        json_escape(avatar_path, esc_avatar, sizeof(esc_avatar));
        snprintf(icon_json, sizeof(icon_json),
                 "\"type\": \"Url\", \"parameters\": { \"url\": \"%s\" }",
                 esc_avatar);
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
             "          \"icon\": { \"type\": \"Predefined\", \"parameters\": { \"icon\": \"download\" } },\n"
             "          \"message\": { \"body\": \"%s\" }\n"
             "        }\n"
             "      }\n"
             "    }\n"
             "  },\n"
             "  \"createdDateTime\": \"%s\",\n"
             "  \"localNotificationId\": \"%s\"\n"
             "}",
             icon_json, esc_bottom, esc_top, esc_bottom, timestamp, notif_id);

    return sceNotificationSend(user_id, true, payload);
}

int main(void) {
    int user_id = SCE_NOTIFICATION_LOCAL_USER_ID_SYSTEM;
    char username[SCE_USER_SERVICE_MAX_USER_NAME_LENGTH + 1];
    char avatar_path[256];
    char welcome_line[96];
    char id1[64];
    char id2[64];
    long ts = (long)time(NULL);
    int has_avatar;
    int rc1;
    int rc2;

    resolve_active_user(&user_id, username, sizeof(username));
    has_avatar = resolve_user_avatar(user_id, avatar_path, sizeof(avatar_path));

    snprintf(welcome_line, sizeof(welcome_line), "Welcome, %s!", username);
    snprintf(id1, sizeof(id1), "ps5jb_welcome_1_%ld", ts);
    snprintf(id2, sizeof(id2), "ps5jb_welcome_2_%ld", ts + 1);

    sleep(WELCOME_INITIAL_DELAY_SEC);

    rc1 = send_toast(user_id,
                     has_avatar ? avatar_path : NULL,
                     "Your PS5 Is Successfully Jailbroken",
                     welcome_line,
                     id1);

    sleep(WELCOME_NOTIFY_DELAY_SEC);

    rc2 = send_toast(SCE_NOTIFICATION_LOCAL_USER_ID_SYSTEM,
                     NULL,
                     "PS5 Jailbreak Enabled",
                     "Play Has No Limits Now",
                     id2);

    return (rc1 == 0 && rc2 == 0) ? 0 : 1;
}
