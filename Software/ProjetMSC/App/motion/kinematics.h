#ifndef KINEMATICS_H
#define KINEMATICS_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  double x;
  double y;
  double z;
} motion_vec3_t;

typedef struct {
  double w;
  double x;
  double y;
  double z;
} motion_quat_t;

/* Angle wrapping (double slip ring: continuous 360 deg on both axes) */
double motion_wrap_360(double deg);
double motion_wrap_180(double deg);
double motion_shortest_delta_deg(double current_deg, double target_deg);

/* Quaternion algebra */
motion_quat_t motion_quat_normalize(motion_quat_t q);
motion_quat_t motion_quat_conjugate(motion_quat_t q);
motion_quat_t motion_quat_mul(motion_quat_t a, motion_quat_t b);
motion_vec3_t motion_quat_rotate_vec3(motion_quat_t q, motion_vec3_t v);

/* ENU conversions: X=East, Y=North, Z=Up (Az=0 North, Az=90 East, El=+90 Zenith) */
motion_vec3_t motion_azalt_to_vec3(double az_deg, double el_deg);
void motion_vec3_to_azalt(motion_vec3_t v, double *az_deg, double *el_deg);

/**
 * @brief Transform a sky target (Az, El) in the Earth ENU frame into mechanical
 *        (Az, El) angles in the tilted/rotated base frame.
 */
void motion_sky_to_base_azalt(motion_quat_t q_earth_from_base,
                              double sky_az_deg,
                              double sky_el_deg,
                              double *mech_az_deg,
                              double *mech_el_deg);

/**
 * @brief Angle in degrees between two 3D direction vectors (0..180 deg).
 */
double motion_angle_between_deg(motion_vec3_t a, motion_vec3_t b);

#ifdef __cplusplus
}
#endif

#endif /* KINEMATICS_H */
