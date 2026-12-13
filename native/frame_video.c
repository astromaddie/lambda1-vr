// The GLX context is already current. Only OpenXR determines the display size.
#include "common.h"
#include "client.h"
#include "gl_local.h"
#include "gl_vidnt.h"

void TBXR_GetScreenRes(int *, int *);

void R_ChangeDisplaySettings(int width, int height, qboolean fullscreen)
{
    TBXR_GetScreenRes(&width, &height);
    R_SaveVideoMode(width, height);
    host.window_center_x = width / 2;
    host.window_center_y = height / 2;
    glState.wideScreen = true;
}

void R_ChangeDisplaySettingsFast(int width, int height)
{
    Cvar_SetFloat("width", width);
    Cvar_SetFloat("height", height);
    glState.width = width;
    glState.height = height;
    host.window_center_x = width / 2;
    host.window_center_y = height / 2;
    glState.wideScreen = true;
    SCR_VidInit();
}

qboolean VID_SetMode(void)
{
    // Xash applies the gamma tables when it uploads textures.
    BuildGammaTable(vid_gamma->value, vid_texgamma->value);
    R_ChangeDisplaySettings(0, 0, false);
    return true;
}

void VID_DestroyWindow(void) {}
void VID_RestoreScreenResolution(void) {}
