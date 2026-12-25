// Settings stub for the phone-gateway glue suite: only the members src/phone_gw.cpp, src/phone_gw.h and the
// drain touch. Types as in src/meshcom_settings.h.
#pragma once

#ifndef NATIVE_BUILD
#error "test stub header used outside the native test build"
#endif

struct s_meshcom_settings
{
    char node_gwsrv[3] = {'O', 'E', 0};
    char node_gwlab[48] = {0};
    char node_ownntp[40] = {0};
    int node_hamnet_only = 0;
    int bt_code = 0;
    bool node_hasIPaddress = false;
    bool node_gwphone = false;
};

extern s_meshcom_settings meshcom_settings;
