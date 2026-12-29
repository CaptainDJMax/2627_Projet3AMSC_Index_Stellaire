#include "motion/kinematics.h"

#include <math.h>
#include <stddef.h>

#define MOTION_PI         3.14159265358979323846
#define MOTION_DEG_TO_RAD (MOTION_PI / 180.0)
#define MOTION_RAD_TO_DEG (180.0 / MOTION_PI)

static double clamp_d(double v, double lo, double hi)
{
  if (v < lo)
  {
    return lo;
  }
  if (v > hi)
  {
    return hi;
  }
  return v;
}

double motion_wrap_360(double deg)
{
  double w = fmod(deg, 360.0);
  if (w < 0.0)
  {
    w += 360.0;
  }
  if (w >= 360.0)
  {
    w = 0.0;
  }
  return w;
}

double motion_wrap_180(double deg)
{
  double w = fmod(deg + 180.0, 360.0);
  if (w < 0.0)
  {
    w += 360.0;
  }
  return w - 180.0;
}

double motion_shortest_delta_deg(double current_deg, double target_deg)
{
  return motion_wrap_180(target_deg - current_deg);
}

motion_quat_t motion_quat_normalize(motion_quat_t q)
{
  double norm = sqrt((q.w * q.w) + (q.x * q.x) + (q.y * q.y) + (q.z * q.z));
  if (norm < 1e-12)
  {
    motion_quat_t id = { 1.0, 0.0, 0.0, 0.0 };
    return id;
  }
  double inv = 1.0 / norm;
  motion_quat_t out = { q.w * inv, q.x * inv, q.y * inv, q.z * inv };
  return out;
}

motion_quat_t motion_quat_conjugate(motion_quat_t q)
{
  motion_quat_t out = { q.w, -q.x, -q.y, -q.z };
  return out;
}

motion_quat_t motion_quat_mul(motion_quat_t a, motion_quat_t b)
{
  motion_quat_t out;
  out.w = (a.w * b.w) - (a.x * b.x) - (a.y * b.y) - (a.z * b.z);
  out.x = (a.w * b.x) + (a.x * b.w) + (a.y * b.z) - (a.z * b.y);
  out.y = (a.w * b.y) - (a.x * b.z) + (a.y * b.w) + (a.z * b.x);
  out.z = (a.w * b.z) + (a.x * b.y) - (a.y * b.x) + (a.z * b.w);
  return out;
}

motion_vec3_t motion_quat_rotate_vec3(motion_quat_t q, motion_vec3_t v)
{
  /* v' = v + w * t + cross(q.xyz, t), where t = 2 * cross(q.xyz, v) */
  double tx = 2.0 * ((q.y * v.z) - (q.z * v.y));
  double ty = 2.0 * ((q.z * v.x) - (q.x * v.z));
  double tz = 2.0 * ((q.x * v.y) - (q.y * v.x));

  motion_vec3_t out;
  out.x = v.x + (q.w * tx) + ((q.y * tz) - (q.z * ty));
  out.y = v.y + (q.w * ty) + ((q.z * tx) - (q.x * tz));
  out.z = v.z + (q.w * tz) + ((q.x * ty) - (q.y * tx));
  return out;
}

motion_vec3_t motion_azalt_to_vec3(double az_deg, double el_deg)
{
  double az = az_deg * MOTION_DEG_TO_RAD;
  double el = el_deg * MOTION_DEG_TO_RAD;
  double cos_el = cos(el);

  motion_vec3_t v;
  v.x = cos_el * sin(az); /* East  */
  v.y = cos_el * cos(az); /* North */
  v.z = sin(el);          /* Up    */
  return v;
}

void motion_vec3_to_azalt(motion_vec3_t v, double *az_deg, double *el_deg)
{
  double norm = sqrt((v.x * v.x) + (v.y * v.y) + (v.z * v.z));
  if (norm < 1e-12)
  {
    if (az_deg != NULL)
    {
      *az_deg = 0.0;
    }
    if (el_deg != NULL)
    {
      *el_deg = 0.0;
    }
    return;
  }

  double inv = 1.0 / norm;
  double nx = v.x * inv;
  double ny = v.y * inv;
  double nz = v.z * inv;

  if (el_deg != NULL)
  {
    *el_deg = asin(clamp_d(nz, -1.0, 1.0)) * MOTION_RAD_TO_DEG;
  }
  if (az_deg != NULL)
  {
    double horiz = hypot(nx, ny);
    if (horiz < 1e-12)
    {
      *az_deg = 0.0;
    }
    else
    {
      *az_deg = motion_wrap_360(atan2(nx, ny) * MOTION_RAD_TO_DEG);
    }
  }
}

void motion_sky_to_base_azalt(motion_quat_t q_earth_from_base,
                              double sky_az_deg,
                              double sky_el_deg,
                              double *mech_az_deg,
                              double *mech_el_deg)
{
  motion_quat_t q = motion_quat_normalize(q_earth_from_base);
  if (fabs(q.w) > (1.0 - 1e-12))
  {
    /* Identity base orientation: preserve full 0..360 deg on both axes */
    if (mech_az_deg != NULL)
    {
      *mech_az_deg = motion_wrap_360(sky_az_deg);
    }
    if (mech_el_deg != NULL)
    {
      *mech_el_deg = motion_wrap_360(sky_el_deg);
    }
    return;
  }

  motion_vec3_t v_earth = motion_azalt_to_vec3(sky_az_deg, sky_el_deg);
  motion_quat_t q_base_from_earth = motion_quat_conjugate(q);
  motion_vec3_t v_base = motion_quat_rotate_vec3(q_base_from_earth, v_earth);

  double az0 = 0.0;
  double el0 = 0.0;
  motion_vec3_to_azalt(v_base, &az0, &el0);

  /* Preserve flipped elevation hemisphere (90..270 deg) for double slip ring */
  bool flipped = (cos(sky_el_deg * MOTION_DEG_TO_RAD) < 0.0);
  if (flipped)
  {
    az0 = motion_wrap_360(az0 + 180.0);
    el0 = motion_wrap_360(180.0 - el0);
  }
  else
  {
    el0 = motion_wrap_360(el0);
  }

  if (mech_az_deg != NULL)
  {
    *mech_az_deg = az0;
  }
  if (mech_el_deg != NULL)
  {
    *mech_el_deg = el0;
  }
}

double motion_angle_between_deg(motion_vec3_t a, motion_vec3_t b)
{
  double na = sqrt((a.x * a.x) + (a.y * a.y) + (a.z * a.z));
  double nb = sqrt((b.x * b.x) + (b.y * b.y) + (b.z * b.z));
  if ((na < 1e-12) || (nb < 1e-12))
  {
    return 0.0;
  }
  double dot = ((a.x * b.x) + (a.y * b.y) + (a.z * b.z)) / (na * nb);
  return acos(clamp_d(dot, -1.0, 1.0)) * MOTION_RAD_TO_DEG;
}
