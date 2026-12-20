#ifndef CSLDR_CAMERA_H
#define CSLDR_CAMERA_H

struct ref_params_s;

void CSLDR_CameraInit(void);
void CSLDR_CameraApplyMovement(struct ref_params_s *pparams);

#endif // CSLDR_CAMERA_H
