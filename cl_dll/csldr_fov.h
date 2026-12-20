#ifndef CSLDR_FOV_H
#define CSLDR_FOV_H

extern float g_csldrFovScale;
extern int g_csldrFovValueOriginal;

void CSLDR_FovInit(void);
void CSLDR_FovThink(void);
void CSLDR_SetFOV(int fov);
float CSLDR_GetCurrentFov(void);

#endif // CSLDR_FOV_H
