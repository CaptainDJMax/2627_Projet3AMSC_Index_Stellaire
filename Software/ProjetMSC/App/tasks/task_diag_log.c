#include "tasks/task_diag_log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FreeRTOS.h"
#include "bsp/bsp_rtc.h"
#include "bsp/bsp_tim7.h"
#include "bsp/bsp_uart_dma.h"
#include "cli/cli_line_editor.h"
#include "iwdg.h"
#include "main.h"
#include "task.h"
#include "tasks/app_state.h"

#define CLI_TX_TIMEOUT_MS 150U

static cli_line_editor_t s_editor;
static char              s_cmd_buf[CLI_LINE_MAX];
static char              s_out_buf[512];

static void cli_write_cb(void *ctx, const char *data, size_t len)
{
  (void)ctx;
  (void)BSP_UartDma_SendUart9((const uint8_t *)data, len, CLI_TX_TIMEOUT_MS);
}

static void cli_print(const char *msg)
{
  (void)BSP_UartDma_PrintUart9(msg, CLI_TX_TIMEOUT_MS);
}

static void fmt_fixed2(char *out, size_t size, double val)
{
  int32_t scaled = (int32_t)((val >= 0.0) ? ((val * 100.0) + 0.5) : ((val * 100.0) - 0.5));
  (void)snprintf(out, size, "%s%ld.%02ld",
                 (scaled < 0) ? "-" : "",
                 (long)labs(scaled / 100),
                 (long)labs(scaled % 100));
}

static void fmt_fixed4(char *out, size_t size, double val)
{
  int32_t scaled = (int32_t)((val >= 0.0) ? ((val * 10000.0) + 0.5) : ((val * 10000.0) - 0.5));
  (void)snprintf(out, size, "%s%ld.%04ld",
                 (scaled < 0) ? "-" : "",
                 (long)labs(scaled / 10000),
                 (long)labs(scaled % 10000));
}

static const char *fsm_state_name(app_fsm_state_t fsm)
{
  switch (fsm)
  {
    case FSM_BOOT:        return "BOOT";
    case FSM_IDLE:        return "IDLE";
    case FSM_CALIBRATING: return "CALIBRATING";
    case FSM_SLEWING:     return "SLEWING";
    case FSM_TRACKING:    return "TRACKING";
    case FSM_PARKED:      return "PARKED";
    case FSM_FAULT:       return "FAULT";
    default:              return "INCONNU";
  }
}

static const char *ctrl_mode_name(ctrl_mode_t mode)
{
  return (mode == CTRL_MODE_BNO_PID)
             ? "BNO_PID (boucle IMU)"
             : "STEP_TRACKING (pas)";
}

static const char *chopper_mode_name(tmc_chopper_mode_t mode)
{
  switch (mode)
  {
    case TMC_CHOP_SILENT: return "SILENT (StealthChop force + 1/64)";
    case TMC_CHOP_SPREAD: return "SPREAD (SpreadCycle force)";
    case TMC_CHOP_AUTO:
    default:              return "AUTO (StealthChop->SpreadCycle)";
  }
}

static bool parse_chopper_arg(const char *arg, tmc_chopper_mode_t *out)
{
  if ((arg == NULL) || (out == NULL))
  {
    return false;
  }
  if ((strcmp(arg, "silent") == 0) || (strcmp(arg, "stealth") == 0))
  {
    *out = TMC_CHOP_SILENT;
    return true;
  }
  if (strcmp(arg, "auto") == 0)
  {
    *out = TMC_CHOP_AUTO;
    return true;
  }
  if (strcmp(arg, "spread") == 0)
  {
    *out = TMC_CHOP_SPREAD;
    return true;
  }
  return false;
}

static const char *tmc_status_desc(tmc2209_status_t st)
{
  switch (st)
  {
    case TMC2209_OK:          return "OK";
    case TMC2209_ERR_PARAM:   return "ERR_PARAM";
    case TMC2209_ERR_BUS:     return "ERR_BUS (pas de reponse UART / verif +20V)";
    case TMC2209_ERR_FRAME:   return "ERR_FRAME (trame invalide)";
    case TMC2209_ERR_CRC:     return "ERR_CRC (CRC invalide)";
    case TMC2209_ERR_VERSION: return "ERR_VERSION (puce != 0x21)";
    case TMC2209_ERR_IFCNT:   return "ERR_IFCNT (ecriture non acquittee)";
    default:                  return "ERR_INCONNU";
  }
}

static const char *tmc_short_state(bool ok, tmc2209_status_t err)
{
  if (ok)
  {
    return "OK";
  }
  switch (err)
  {
    case TMC2209_ERR_PARAM:   return "ERR_PARAM";
    case TMC2209_ERR_BUS:     return "ERR_BUS";
    case TMC2209_ERR_FRAME:   return "ERR_FRAME";
    case TMC2209_ERR_CRC:     return "ERR_CRC";
    case TMC2209_ERR_VERSION: return "ERR_VERSION";
    case TMC2209_ERR_IFCNT:   return "ERR_IFCNT";
    default:                  return "ERR";
  }
}

static void append_token(char *out, size_t size, size_t *pos, const char *tok)
{
  if (*pos >= (size - 1U))
  {
    return;
  }
  int n = snprintf(out + *pos, size - *pos, "%s%s", (*pos > 0U) ? ", " : "", tok);
  if (n > 0)
  {
    size_t adv = (size_t)n;
    *pos = ((*pos + adv) < size) ? (*pos + adv) : (size - 1U);
  }
}

static void format_diag_fault(uint32_t mask, char *out, size_t size)
{
  if (mask == 0U)
  {
    (void)snprintf(out, size, "AUCUN");
    return;
  }

  char flags[32];
  size_t pos = 0U;
  flags[0] = '\0';
  if ((mask & BSP_DIAG_FAULT_AZ_BIT) != 0U)
  {
    append_token(flags, sizeof(flags), &pos, "AZ");
  }
  if ((mask & BSP_DIAG_FAULT_EL_BIT) != 0U)
  {
    append_token(flags, sizeof(flags), &pos, "EL");
  }
  (void)snprintf(out, size, "0x%lX [%s]", (unsigned long)mask, (pos > 0U) ? flags : "?");
}

static void format_tmc_alerts(const tmc2209_diag_t *d, char *out, size_t size)
{
  size_t pos = 0U;
  out[0] = '\0';

  if (d->ot)    { append_token(out, size, &pos, "Surchauffe(OT)"); }
  if (d->otpw)  { append_token(out, size, &pos, "Pre-alerte-T(OTPW)"); }
  if (d->s2ga)  { append_token(out, size, &pos, "Court-circuit-GND-A"); }
  if (d->s2gb)  { append_token(out, size, &pos, "Court-circuit-GND-B"); }
  if (d->s2vsa) { append_token(out, size, &pos, "Court-circuit-VS-A"); }
  if (d->s2vsb) { append_token(out, size, &pos, "Court-circuit-VS-B"); }
  if (d->ola)   { append_token(out, size, &pos, "Bobine-ouverte-A"); }
  if (d->olb)   { append_token(out, size, &pos, "Bobine-ouverte-B"); }

  if (d->t157)      { append_token(out, size, &pos, "T>157C"); }
  else if (d->t150) { append_token(out, size, &pos, "T>150C"); }
  else if (d->t143) { append_token(out, size, &pos, "T>143C"); }
  else if (d->t120) { append_token(out, size, &pos, "T>120C"); }

  if (pos == 0U)
  {
    (void)snprintf(out, size, "AUCUNE");
  }
}

static void cmd_print_help(void)
{
  cli_print(
      "=== Commandes disponibles ===\r\n"
      "  status                       : etat systeme, moteurs, poulies et capteurs\r\n"
      "  goto <az> <el> [silent|auto|spread] : pointer (0..360 deg sur les 2 axes)\r\n"
      "  move <d_az> <d_el> [silent|auto|spread] : deplacement relatif (ex: move 360 0)\r\n"
      "  park                         : retour a la position parking\r\n"
      "  stop                         : arret immediat des deux axes\r\n"
      "  zero                         : definir la position actuelle comme (0, 0)\r\n"
      "  enable <0|1>                 : couper (0) ou alimenter (1) les moteurs\r\n"
      "  clearfault                   : acquitter le verrou de defaut DIAG\r\n"
      "  mode <step|pid>              : mode pas-a-pas (step) ou boucle IMU (pid)\r\n");
  cli_print(
      "  gear <az|el> <in> <out>      : dents poulie moteur (in) / sortie (out)\r\n"
      "  sensor <imu_m|imu_f|gnss> <0|1> : activer/desactiver un capteur\r\n"
      "  tip <3v3> <5v>               : alim embout (MCP23008, 0 ou 1)\r\n"
      "  tmc [auto|silent|spread]     : diag TMC2209 ou reglage mode chopper\r\n"
      "  imu                          : etat des centrales BNO055 et du MCP23008\r\n"
      "  gnss                         : etat fix GPS, satellites et trames NMEA\r\n"
      "  cal                          : calibration IMU base (capture offsets)\r\n"
      "  save                         : sauvegarder la config en Flash\r\n"
      "Astuce : fleches Haut/Bas (ou Ctrl+P/Ctrl+N) = historique, Ctrl+C = annuler, Ctrl+U = effacer.\r\n");
}

static void cmd_print_status(void)
{
  app_system_snapshot_t sys;
  app_motion_snapshot_t mot;
  app_config_t          cfg;
  AppState_GetSystemSnapshot(&sys);
  AppState_GetMotionSnapshot(&mot);
  AppState_GetConfig(&cfg);

  char fault_s[48];
  format_diag_fault(sys.fault_code, fault_s, sizeof(fault_s));

  (void)snprintf(
      s_out_buf, sizeof(s_out_buf),
      "--- ETAT SYSTEME ---\r\n"
      "  Machine d'etat : %s\r\n"
      "  Mode controle  : %s\r\n"
      "  Mode TMC2209   : %s\r\n"
      "  Horloge RTC    : %s\r\n"
      "  Defaut DIAG    : %s\r\n",
      fsm_state_name(sys.fsm),
      ctrl_mode_name(mot.ctrl_mode),
      chopper_mode_name(mot.chopper_mode),
      sys.time_valid ? "SYNCHRONISEE" : "NON SYNCHRONISEE",
      fault_s);
  cli_print(s_out_buf);

  char az_s[16], taz_s[16], el_s[16], tel_s[16];
  fmt_fixed2(az_s, sizeof(az_s), mot.az_deg);
  fmt_fixed2(taz_s, sizeof(taz_s), mot.target_az_deg);
  fmt_fixed2(el_s, sizeof(el_s), mot.el_deg);
  fmt_fixed2(tel_s, sizeof(tel_s), mot.target_el_deg);

  (void)snprintf(
      s_out_buf, sizeof(s_out_buf),
      "--- MOTEURS & POSITION ---\r\n"
      "  Azimut    : %s deg (cible %s deg) | 1/%u micropas | Puissance %s | TMC %s\r\n"
      "              u256=%ld | Poulie GT2 : %u -> %u dents\r\n"
      "  Elevation : %s deg (cible %s deg) | 1/%u micropas | Puissance %s | TMC %s\r\n"
      "              u256=%ld | Poulie GT2 : %u -> %u dents\r\n"
      "--- CAPTEURS ACTIFS ---\r\n"
      "  IMU base (Mere) : %s | IMU bras (Fils) : %s | GNSS : %s\r\n",
      az_s, taz_s, (unsigned)mot.az_microsteps,
      mot.az_enabled ? "ON" : "OFF",
      tmc_short_state(mot.tmc_az_ok, mot.tmc_az_err),
      (long)mot.az_u256,
      (unsigned)cfg.az_in_teeth, (unsigned)cfg.az_out_teeth,
      el_s, tel_s, (unsigned)mot.el_microsteps,
      mot.el_enabled ? "ON" : "OFF",
      tmc_short_state(mot.tmc_el_ok, mot.tmc_el_err),
      (long)mot.el_u256,
      (unsigned)cfg.el_in_teeth, (unsigned)cfg.el_out_teeth,
      cfg.imu_m_enabled ? "OUI" : "NON",
      cfg.imu_f_enabled ? "OUI" : "NON",
      cfg.gnss_enabled ? "OUI" : "NON");
  cli_print(s_out_buf);
}

static void print_tmc_axis(const char *label,
                           bool ok,
                           tmc2209_status_t err,
                           const tmc2209_diag_t *diag)
{
  if (!ok)
  {
    (void)snprintf(s_out_buf, sizeof(s_out_buf),
                   "  %s : %s\r\n", label, tmc_status_desc(err));
    cli_print(s_out_buf);
    return;
  }

  char alerts[128];
  format_tmc_alerts(diag, alerts, sizeof(alerts));

  (void)snprintf(
      s_out_buf, sizeof(s_out_buf),
      "  %s : UART OK\r\n"
      "    Courant CS=%u/31 | Mode=%s | Immobile=%s\r\n"
      "    Alertes=%s\r\n"
      "    TSTEP=%lu | StallGuard=%u | GSTAT=0x%02X\r\n",
      label,
      (unsigned)diag->cs_actual,
      diag->stealth ? "StealthChop" : "SpreadCycle",
      diag->stst ? "OUI" : "NON",
      alerts,
      (unsigned long)diag->tstep,
      (unsigned)diag->sg_result,
      (unsigned)diag->gstat);
  cli_print(s_out_buf);
}

static void cmd_print_tmc(void)
{
  app_motion_snapshot_t mot;
  AppState_GetMotionSnapshot(&mot);

  char fault_s[48];
  format_diag_fault(mot.diag_fault_mask, fault_s, sizeof(fault_s));

  (void)snprintf(s_out_buf, sizeof(s_out_buf),
                 "--- DRIVERS TMC2209 (Mode : %s | Verrou DIAG : %s) ---\r\n",
                 chopper_mode_name(mot.chopper_mode),
                 fault_s);
  cli_print(s_out_buf);

  print_tmc_axis("Azimut", mot.tmc_az_ok, mot.tmc_az_err, &mot.diag_az);
  print_tmc_axis("Elevation", mot.tmc_el_ok, mot.tmc_el_err, &mot.diag_el);
}

static void print_imu_axis(const char *label,
                           bool enabled,
                           bool ok,
                           const motion_quat_t *q,
                           const bno055_calib_t *cal)
{
  if (!enabled)
  {
    (void)snprintf(s_out_buf, sizeof(s_out_buf), "  %s : DESACTIVEE\r\n", label);
    cli_print(s_out_buf);
    return;
  }
  if (!ok)
  {
    (void)snprintf(s_out_buf, sizeof(s_out_buf), "  %s : ABSENTE/ERREUR\r\n", label);
    cli_print(s_out_buf);
    return;
  }

  char w[16], x[16], y[16], z[16];
  fmt_fixed2(w, sizeof(w), q->w);
  fmt_fixed2(x, sizeof(x), q->x);
  fmt_fixed2(y, sizeof(y), q->y);
  fmt_fixed2(z, sizeof(z), q->z);

  (void)snprintf(
      s_out_buf, sizeof(s_out_buf),
      "  %s : OK | Quaternion (w=%s, x=%s, y=%s, z=%s)\r\n"
      "    Calibration (0..3) : Sys=%u Gyr=%u Acc=%u Mag=%u\r\n",
      label, w, x, y, z,
      (unsigned)cal->sys, (unsigned)cal->gyr,
      (unsigned)cal->acc, (unsigned)cal->mag);
  cli_print(s_out_buf);
}

static void cmd_print_imu(void)
{
  app_config_t cfg;
  app_imu_snapshot_t imu;
  AppState_GetConfig(&cfg);
  AppState_GetImuSnapshot(&imu);

  cli_print("--- CENTRALES INERTIELLES BNO055 & EMBOUT ---\r\n");
  print_imu_axis("IMU Base (Mere)", cfg.imu_m_enabled, imu.imu_m_ok, &imu.q_m, &imu.cal_m);
  print_imu_axis("IMU Bras (Fils)", cfg.imu_f_enabled, imu.imu_f_ok, &imu.q_f, &imu.cal_f);

  (void)snprintf(
      s_out_buf, sizeof(s_out_buf),
      "  Embout MCP23008 : %s | Alim +3.3V=%s | Alim +5V=%s\r\n",
      imu.mcp_present ? "PRESENT" : "ABSENT",
      imu.tip_3v3_on ? "ON" : "OFF",
      imu.tip_5v_on ? "ON" : "OFF");
  cli_print(s_out_buf);
}

static void cmd_print_gnss(void)
{
  app_gnss_snapshot_t g;
  AppState_GetGnssSnapshot(&g);

  char lat[20], lon[20], alt[20];
  fmt_fixed4(lat, sizeof(lat), g.pvt.lat_deg);
  fmt_fixed4(lon, sizeof(lon), g.pvt.lon_deg);
  fmt_fixed2(alt, sizeof(alt), g.pvt.alt_m);

  (void)snprintf(
      s_out_buf, sizeof(s_out_buf),
      "--- RECEPTEUR GNSS ---\r\n"
      "  Fix position : %s | Satellites : %u\r\n"
      "  Position     : Lat=%s deg | Lon=%s deg | Alt=%s m\r\n"
      "  Trames NMEA  : %lu valides | %lu erreurs checksum\r\n",
      g.pvt.pos_valid ? "VALIDE" : "AUCUN FIX",
      (unsigned)g.pvt.num_sats,
      lat, lon, alt,
      (unsigned long)g.valid_sentences,
      (unsigned long)g.checksum_errors);
  cli_print(s_out_buf);
}

static void handle_cli_line(char *line)
{
  char *tok = strtok(line, " \t");
  if (tok == NULL)
  {
    return;
  }

  if (strcmp(tok, "help") == 0)
  {
    cmd_print_help();
  }
  else if (strcmp(tok, "status") == 0)
  {
    cmd_print_status();
  }
  else if (strcmp(tok, "goto") == 0)
  {
    char *s_az   = strtok(NULL, " \t");
    char *s_el   = strtok(NULL, " \t");
    char *s_chop = strtok(NULL, " \t");
    if ((s_az != NULL) && (s_el != NULL))
    {
      tmc_chopper_mode_t chop = TMC_CHOP_AUTO;
      bool set_chop = false;
      if (s_chop != NULL)
      {
        if (!parse_chopper_arg(s_chop, &chop))
        {
          cli_print("ERREUR usage : goto <az_deg> <el_deg> [silent|auto|spread]\r\n");
          return;
        }
        set_chop = true;
      }
      double az = strtod(s_az, NULL);
      double el = strtod(s_el, NULL);
      sup_cmd_t cmd = {
        .type         = SUP_CMD_GOTO_AZALT,
        .az_deg       = az,
        .el_deg       = el,
        .set_chopper  = set_chop,
        .chopper_mode = chop
      };
      (void)xQueueSend(g_sup_cmd_queue, &cmd, 0U);
      char az_s[16], el_s[16];
      fmt_fixed2(az_s, sizeof(az_s), az);
      fmt_fixed2(el_s, sizeof(el_s), el);
      if (set_chop)
      {
        (void)snprintf(s_out_buf, sizeof(s_out_buf),
                       "OK : pointage vers Az=%s deg, El=%s deg | mode=%s\r\n",
                       az_s, el_s, chopper_mode_name(chop));
      }
      else
      {
        (void)snprintf(s_out_buf, sizeof(s_out_buf),
                       "OK : pointage demande vers Az=%s deg, El=%s deg\r\n",
                       az_s, el_s);
      }
      cli_print(s_out_buf);
    }
    else
    {
      cli_print("ERREUR usage : goto <az_deg> <el_deg> [silent|auto|spread]\r\n");
    }
  }
  else if (strcmp(tok, "move") == 0)
  {
    char *s_az   = strtok(NULL, " \t");
    char *s_el   = strtok(NULL, " \t");
    char *s_chop = strtok(NULL, " \t");
    if ((s_az != NULL) && (s_el != NULL))
    {
      tmc_chopper_mode_t chop = TMC_CHOP_AUTO;
      bool set_chop = false;
      if (s_chop != NULL)
      {
        if (!parse_chopper_arg(s_chop, &chop))
        {
          cli_print("ERREUR usage : move <d_az_deg> <d_el_deg> [silent|auto|spread]\r\n");
          return;
        }
        set_chop = true;
      }
      double daz = strtod(s_az, NULL);
      double del = strtod(s_el, NULL);
      sup_cmd_t cmd = {
        .type         = SUP_CMD_MOVE_REL,
        .az_deg       = daz,
        .el_deg       = del,
        .set_chopper  = set_chop,
        .chopper_mode = chop
      };
      (void)xQueueSend(g_sup_cmd_queue, &cmd, 0U);
      char az_s[16], el_s[16];
      fmt_fixed2(az_s, sizeof(az_s), daz);
      fmt_fixed2(el_s, sizeof(el_s), del);
      if (set_chop)
      {
        (void)snprintf(s_out_buf, sizeof(s_out_buf),
                       "OK : deplacement relatif dAz=%s deg, dEl=%s deg | mode=%s\r\n",
                       az_s, el_s, chopper_mode_name(chop));
      }
      else
      {
        (void)snprintf(s_out_buf, sizeof(s_out_buf),
                       "OK : deplacement relatif dAz=%s deg, dEl=%s deg\r\n",
                       az_s, el_s);
      }
      cli_print(s_out_buf);
    }
    else
    {
      cli_print("ERREUR usage : move <d_az_deg> <d_el_deg> [silent|auto|spread]\r\n");
    }
  }
  else if (strcmp(tok, "park") == 0)
  {
    sup_cmd_t cmd = { .type = SUP_CMD_PARK };
    (void)xQueueSend(g_sup_cmd_queue, &cmd, 0U);
    cli_print("OK : retour position parking demande\r\n");
  }
  else if (strcmp(tok, "stop") == 0)
  {
    sup_cmd_t cmd = { .type = SUP_CMD_STOP };
    (void)xQueueSend(g_sup_cmd_queue, &cmd, 0U);
    cli_print("OK : arret moteurs demande\r\n");
  }
  else if (strcmp(tok, "zero") == 0)
  {
    sup_cmd_t cmd = { .type = SUP_CMD_ZERO_POS };
    (void)xQueueSend(g_sup_cmd_queue, &cmd, 0U);
    cli_print("OK : position courante remise a (0, 0)\r\n");
  }
  else if (strcmp(tok, "enable") == 0)
  {
    char *s_en = strtok(NULL, " \t");
    if (s_en != NULL)
    {
      bool en = (atoi(s_en) != 0);
      sup_cmd_t cmd = {
        .type   = SUP_CMD_SET_ENABLE,
        .flag_a = en
      };
      (void)xQueueSend(g_sup_cmd_queue, &cmd, 0U);
      cli_print(en ? "OK : alimentation moteurs ACTIVEE\r\n"
                   : "OK : alimentation moteurs COUPEE\r\n");
    }
    else
    {
      cli_print("ERREUR usage : enable <0|1>\r\n");
    }
  }
  else if (strcmp(tok, "clearfault") == 0)
  {
    sup_cmd_t cmd = { .type = SUP_CMD_CLEAR_FAULT };
    (void)xQueueSend(g_sup_cmd_queue, &cmd, 0U);
    cli_print("OK : verrou de defaut DIAG acquitte\r\n");
  }
  else if (strcmp(tok, "mode") == 0)
  {
    char *s_mode = strtok(NULL, " \t");
    if ((s_mode != NULL) && (strcmp(s_mode, "pid") == 0))
    {
      sup_cmd_t cmd = { .type = SUP_CMD_SET_MODE, .mode = CTRL_MODE_BNO_PID };
      (void)xQueueSend(g_sup_cmd_queue, &cmd, 0U);
      cli_print("OK : mode BNO_PID (boucle IMU) active\r\n");
    }
    else if ((s_mode != NULL) && (strcmp(s_mode, "step") == 0))
    {
      sup_cmd_t cmd = { .type = SUP_CMD_SET_MODE, .mode = CTRL_MODE_STEP_TRACKING };
      (void)xQueueSend(g_sup_cmd_queue, &cmd, 0U);
      cli_print("OK : mode STEP_TRACKING (pas) active\r\n");
    }
    else
    {
      cli_print("ERREUR usage : mode <step|pid>\r\n");
    }
  }
  else if (strcmp(tok, "gear") == 0)
  {
    char *s_ax  = strtok(NULL, " \t");
    char *s_in  = strtok(NULL, " \t");
    char *s_out = strtok(NULL, " \t");
    if ((s_ax != NULL) && (s_in != NULL) && (s_out != NULL))
    {
      int in_t  = atoi(s_in);
      int out_t = atoi(s_out);
      if ((in_t > 0) && (out_t > 0) &&
          ((strcmp(s_ax, "az") == 0) || (strcmp(s_ax, "el") == 0)))
      {
        bool is_az = (strcmp(s_ax, "az") == 0);
        sup_cmd_t cmd = {
          .type      = SUP_CMD_SET_GEAR,
          .axis_id   = is_az ? MOTION_AXIS_AZ : MOTION_AXIS_EL,
          .in_teeth  = (uint16_t)in_t,
          .out_teeth = (uint16_t)out_t
        };
        (void)xQueueSend(g_sup_cmd_queue, &cmd, 0U);
        (void)snprintf(s_out_buf, sizeof(s_out_buf),
                       "OK : poulie %s reglee sur %d -> %d dents (lancer 'save' pour memoriser)\r\n",
                       is_az ? "Azimut" : "Elevation", in_t, out_t);
        cli_print(s_out_buf);
      }
      else
      {
        cli_print("ERREUR usage : gear <az|el> <dents_entree> <dents_sortie>\r\n");
      }
    }
    else
    {
      cli_print("ERREUR usage : gear <az|el> <dents_entree> <dents_sortie>\r\n");
    }
  }
  else if (strcmp(tok, "sensor") == 0)
  {
    char *s_id = strtok(NULL, " \t");
    char *s_en = strtok(NULL, " \t");
    if ((s_id != NULL) && (s_en != NULL))
    {
      bool en = (atoi(s_en) != 0);
      sup_cmd_t cmd = { .type = SUP_CMD_SET_SENSOR_CFG, .flag_a = en };
      const char *sensor_label = NULL;
      if (strcmp(s_id, "imu_m") == 0)
      {
        cmd.sensor_id = SENSOR_IMU_M;
        sensor_label = "IMU Base (Mere)";
      }
      else if (strcmp(s_id, "imu_f") == 0)
      {
        cmd.sensor_id = SENSOR_IMU_F;
        sensor_label = "IMU Bras (Fils)";
      }
      else if (strcmp(s_id, "gnss") == 0)
      {
        cmd.sensor_id = SENSOR_GNSS;
        sensor_label = "GNSS";
      }
      else
      {
        cli_print("ERREUR usage : sensor <imu_m|imu_f|gnss> <0|1>\r\n");
        return;
      }
      (void)xQueueSend(g_sup_cmd_queue, &cmd, 0U);
      (void)snprintf(s_out_buf, sizeof(s_out_buf),
                     "OK : capteur %s %s (lancer 'save' pour memoriser)\r\n",
                     sensor_label, en ? "ACTIVE" : "DESACTIVE");
      cli_print(s_out_buf);
    }
    else
    {
      cli_print("ERREUR usage : sensor <imu_m|imu_f|gnss> <0|1>\r\n");
    }
  }
  else if (strcmp(tok, "tip") == 0)
  {
    char *s3 = strtok(NULL, " \t");
    char *s5 = strtok(NULL, " \t");
    if ((s3 != NULL) && (s5 != NULL))
    {
      bool v3 = (atoi(s3) != 0);
      bool v5 = (atoi(s5) != 0);
      sup_cmd_t cmd = {
        .type   = SUP_CMD_TIP_POWER,
        .flag_a = v3,
        .flag_b = v5
      };
      (void)xQueueSend(g_sup_cmd_queue, &cmd, 0U);
      (void)snprintf(s_out_buf, sizeof(s_out_buf),
                     "OK : alimentation embout demandee (+3.3V=%s, +5V=%s)\r\n",
                     v3 ? "ON" : "OFF", v5 ? "ON" : "OFF");
      cli_print(s_out_buf);
    }
    else
    {
      cli_print("ERREUR usage : tip <3v3:0|1> <5v:0|1>\r\n");
    }
  }
  else if (strcmp(tok, "imu") == 0)
  {
    cmd_print_imu();
  }
  else if (strcmp(tok, "gnss") == 0)
  {
    cmd_print_gnss();
  }
  else if (strcmp(tok, "tmc") == 0)
  {
    char *s_chop = strtok(NULL, " \t");
    if (s_chop != NULL)
    {
      tmc_chopper_mode_t chop = TMC_CHOP_AUTO;
      if (parse_chopper_arg(s_chop, &chop))
      {
        sup_cmd_t cmd = {
          .type         = SUP_CMD_SET_CHOPPER,
          .set_chopper  = true,
          .chopper_mode = chop
        };
        (void)xQueueSend(g_sup_cmd_queue, &cmd, 0U);
        (void)snprintf(s_out_buf, sizeof(s_out_buf),
                       "OK : mode TMC2209 -> %s\r\n", chopper_mode_name(chop));
        cli_print(s_out_buf);
      }
      else
      {
        cli_print("ERREUR usage : tmc [auto|silent|spread]\r\n");
      }
    }
    else
    {
      cmd_print_tmc();
    }
  }
  else if (strcmp(tok, "cal") == 0)
  {
    sup_cmd_t cmd = { .type = SUP_CMD_CALIBRATE };
    (void)xQueueSend(g_sup_cmd_queue, &cmd, 0U);
    cli_print("OK : calibration IMU lancee\r\n");
  }
  else if (strcmp(tok, "save") == 0)
  {
    sup_cmd_t cmd = { .type = SUP_CMD_SAVE_CONFIG };
    (void)xQueueSend(g_sup_cmd_queue, &cmd, 0U);
    cli_print("OK : sauvegarde configuration en Flash demandee\r\n");
  }
  else
  {
    (void)snprintf(s_out_buf, sizeof(s_out_buf),
                   "ERREUR : commande inconnue '%s' (taper 'help')\r\n", tok);
    cli_print(s_out_buf);
  }
}

void TaskDiagLog_Run(void *arg)
{
  (void)arg;

  cli_editor_init(&s_editor, "> ", cli_write_cb, NULL);
  (void)BSP_UartDma_StartUart9Rx(xTaskGetCurrentTaskHandle());

  cli_print("\r\n=== Index Stellaire STM32H7 pret ===\r\n"
            "Taper 'help' pour la liste des commandes (fleches Haut/Bas = historique).\r\n");
  cli_editor_print_prompt(&s_editor);

  TickType_t last_led = xTaskGetTickCount();
  uint8_t rx[32];

  for (;;)
  {
    (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50U));

    if ((AppState_HeartbeatTakeAll() & HB_ALL_CRITICAL) == HB_ALL_CRITICAL)
    {
      (void)HAL_IWDG_Refresh(&hiwdg1);
    }

    size_t n = BSP_UartDma_ReadUart9(rx, sizeof(rx));
    for (size_t i = 0U; i < n; i++)
    {
      if (cli_editor_feed_byte(&s_editor, rx[i], s_cmd_buf, sizeof(s_cmd_buf)))
      {
        handle_cli_line(s_cmd_buf);
        cli_editor_print_prompt(&s_editor);
      }
    }

    TickType_t period = (BSP_TIM7_GetDiagFaultMask() != 0U)
                        ? pdMS_TO_TICKS(100U)
                        : pdMS_TO_TICKS(500U);
    TickType_t now = xTaskGetTickCount();
    if ((now - last_led) >= period)
    {
      last_led = now;
      HAL_GPIO_TogglePin(LED1_ETAT_GPIO_Output_GPIO_Port, LED1_ETAT_GPIO_Output_Pin);
    }
  }
}
