#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WELCOME_NOTIFIER_VERSION "1.0.0"

/* Fallback system user ID when no foreground/initial local user is found. */
#define SCE_NOTIFICATION_LOCAL_USER_ID_SYSTEM 0xFE

/* Seconds to wait on startup before firing the first toast notification. */
#define WELCOME_INITIAL_DELAY_SEC 5

/* Seconds to wait between the first and second toast notification. */
#define WELCOME_NOTIFY_DELAY_SEC 4

#define SCE_USER_SERVICE_MAX_USER_NAME_LENGTH 16

/* libSceNotification */
int sceNotificationSend(int userId, bool isLogged, const char *payload);

/* libSceUserService */
int sceUserServiceInitialize(const int *priority);
int sceUserServiceTerminate(void);
int sceUserServiceGetForegroundUser(int *userId);
int sceUserServiceGetInitialUser(int *userId);
int sceUserServiceGetUserName(int userId, char *userName, size_t size);
int sceUserServiceGetNpAccountId(int userId, uint64_t *accountId);
int sceUserServiceGetNpOfflineAccountId(int userId, uint64_t *accountId);
