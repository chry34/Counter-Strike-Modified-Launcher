#ifndef CSLDR_CROSSHAIR_H
#define CSLDR_CROSSHAIR_H

void CSLDR_CrosshairInit(void);
bool CSLDR_CrosshairEnabled(void);
bool CSLDR_ShouldDrawCrosshair(int weaponId);
void CSLDR_DrawCrosshair(int weaponId);

#endif // CSLDR_CROSSHAIR_H
