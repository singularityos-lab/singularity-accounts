#include "build_clients.h"

#if defined(__has_include)
#if __has_include("singularity_accounts_clients.h")
#include "singularity_accounts_clients.h"
#endif
#endif

#ifndef GOOGLE_CLIENT_ID
#define GOOGLE_CLIENT_ID ""
#endif
#ifndef GOOGLE_CLIENT_SECRET
#define GOOGLE_CLIENT_SECRET ""
#endif
#ifndef MICROSOFT_CLIENT_ID
#define MICROSOFT_CLIENT_ID ""
#endif
#ifndef MICROSOFT_TENANT
#define MICROSOFT_TENANT ""
#endif

const char *singularity_accounts_google_client(void) { return GOOGLE_CLIENT_ID; }

const char *singularity_accounts_google_secret(void) { return GOOGLE_CLIENT_SECRET; }

const char *singularity_accounts_microsoft_client(void) { return MICROSOFT_CLIENT_ID; }

const char *singularity_accounts_microsoft_tenant(void) { return MICROSOFT_TENANT; }
