#include "drivers/gnss_nmea.h"

#include <stdlib.h>
#include <string.h>

#define NMEA_MAX_FIELDS 20U

static int hex_nibble(char c)
{
  if ((c >= '0') && (c <= '9'))
  {
    return (int)(c - '0');
  }
  if ((c >= 'A') && (c <= 'F'))
  {
    return (int)(c - 'A') + 10;
  }
  if ((c >= 'a') && (c <= 'f'))
  {
    return (int)(c - 'a') + 10;
  }
  return -1;
}

static bool verify_checksum(const char *sentence, size_t len, size_t *body_end_out)
{
  /* Expect "$...*XX" */
  if ((len < 4U) || (sentence[0] != '$'))
  {
    return false;
  }

  size_t star = 0U;
  for (size_t i = 1U; i < len; i++)
  {
    if (sentence[i] == '*')
    {
      star = i;
      break;
    }
  }
  if ((star == 0U) || ((star + 3U) != len))
  {
    return false;
  }

  int hi = hex_nibble(sentence[star + 1U]);
  int lo = hex_nibble(sentence[star + 2U]);
  if ((hi < 0) || (lo < 0))
  {
    return false;
  }

  uint8_t calc = 0U;
  for (size_t i = 1U; i < star; i++)
  {
    calc ^= (uint8_t)sentence[i];
  }

  uint8_t expected = (uint8_t)((hi << 4) | lo);
  if (calc != expected)
  {
    return false;
  }

  *body_end_out = star;
  return true;
}

static size_t split_fields(char *body, char *fields[], size_t max_fields)
{
  size_t count = 0U;
  fields[count++] = body;

  for (char *p = body; *p != '\0'; p++)
  {
    if (*p == ',')
    {
      *p = '\0';
      if (count < max_fields)
      {
        fields[count++] = p + 1;
      }
      else
      {
        break;
      }
    }
  }
  return count;
}

static bool parse_time_field(const char *s, gnss_pvt_t *pvt)
{
  if ((s == NULL) || (strlen(s) < 6U))
  {
    return false;
  }
  for (size_t i = 0U; i < 6U; i++)
  {
    if ((s[i] < '0') || (s[i] > '9'))
    {
      return false;
    }
  }

  uint8_t hh = (uint8_t)(((s[0] - '0') * 10) + (s[1] - '0'));
  uint8_t mm = (uint8_t)(((s[2] - '0') * 10) + (s[3] - '0'));
  uint8_t ss = (uint8_t)(((s[4] - '0') * 10) + (s[5] - '0'));
  if ((hh > 23U) || (mm > 59U) || (ss > 60U))
  {
    return false;
  }

  uint16_t ms = 0U;
  if (s[6] == '.')
  {
    uint16_t scale = 100U;
    for (size_t i = 7U; (s[i] >= '0') && (s[i] <= '9') && (scale > 0U); i++)
    {
      ms = (uint16_t)(ms + (uint16_t)((s[i] - '0') * scale));
      scale = (uint16_t)(scale / 10U);
    }
  }

  pvt->hour = hh;
  pvt->minute = mm;
  pvt->second = ss;
  pvt->millisecond = ms;
  pvt->time_valid = true;
  return true;
}

static bool parse_date_field(const char *s, gnss_pvt_t *pvt)
{
  if ((s == NULL) || (strlen(s) != 6U))
  {
    return false;
  }
  for (size_t i = 0U; i < 6U; i++)
  {
    if ((s[i] < '0') || (s[i] > '9'))
    {
      return false;
    }
  }

  uint8_t dd = (uint8_t)(((s[0] - '0') * 10) + (s[1] - '0'));
  uint8_t mo = (uint8_t)(((s[2] - '0') * 10) + (s[3] - '0'));
  uint16_t yy = (uint16_t)(((s[4] - '0') * 10) + (s[5] - '0'));
  if ((dd < 1U) || (dd > 31U) || (mo < 1U) || (mo > 12U))
  {
    return false;
  }

  pvt->day = dd;
  pvt->month = mo;
  pvt->year = (uint16_t)(2000U + yy);
  pvt->date_valid = true;
  return true;
}

static bool parse_coord(const char *val, const char *hemi, bool is_lon, double *out_deg)
{
  if ((val == NULL) || (hemi == NULL) || (val[0] == '\0') || (hemi[0] == '\0'))
  {
    return false;
  }

  size_t deg_digits = is_lon ? 3U : 2U;
  if (strlen(val) < (deg_digits + 2U))
  {
    return false;
  }

  int deg = 0;
  for (size_t i = 0U; i < deg_digits; i++)
  {
    if ((val[i] < '0') || (val[i] > '9'))
    {
      return false;
    }
    deg = (deg * 10) + (val[i] - '0');
  }

  char *endptr = NULL;
  double minutes = strtod(val + deg_digits, &endptr);
  if ((endptr == (val + deg_digits)) || (minutes < 0.0) || (minutes >= 60.0))
  {
    return false;
  }

  double angle = (double)deg + (minutes / 60.0);
  char h = hemi[0];
  if (is_lon)
  {
    if (h == 'W')
    {
      angle = -angle;
    }
    else if (h != 'E')
    {
      return false;
    }
  }
  else
  {
    if (h == 'S')
    {
      angle = -angle;
    }
    else if (h != 'N')
    {
      return false;
    }
  }

  *out_deg = angle;
  return true;
}

static bool parse_double_field(const char *s, double *out)
{
  if ((s == NULL) || (s[0] == '\0'))
  {
    return false;
  }
  char *endptr = NULL;
  double v = strtod(s, &endptr);
  if (endptr == s)
  {
    return false;
  }
  *out = v;
  return true;
}

static bool parse_rmc(char *fields[], size_t nfields, gnss_pvt_t *pvt)
{
  if (nfields < 10U)
  {
    return false;
  }

  (void)parse_time_field(fields[1], pvt);
  (void)parse_date_field(fields[9], pvt);

  bool active = (fields[2][0] == 'A');
  if (active)
  {
    double lat = 0.0;
    double lon = 0.0;
    if (parse_coord(fields[3], fields[4], false, &lat) &&
        parse_coord(fields[5], fields[6], true, &lon))
    {
      pvt->lat_deg = lat;
      pvt->lon_deg = lon;
      pvt->pos_valid = true;
    }

    double spd = 0.0;
    if (parse_double_field(fields[7], &spd))
    {
      pvt->speed_knots = (float)spd;
    }

    double cog = 0.0;
    if (parse_double_field(fields[8], &cog))
    {
      pvt->course_deg = (float)cog;
    }
  }
  else
  {
    pvt->pos_valid = false;
  }

  return true;
}

static bool parse_gga(char *fields[], size_t nfields, gnss_pvt_t *pvt)
{
  if (nfields < 10U)
  {
    return false;
  }

  (void)parse_time_field(fields[1], pvt);

  uint8_t fix_q = (uint8_t)strtoul(fields[6], NULL, 10);
  pvt->fix_quality = fix_q;

  if (fields[7][0] != '\0')
  {
    pvt->num_sats = (uint8_t)strtoul(fields[7], NULL, 10);
  }

  double hdop = 0.0;
  if (parse_double_field(fields[8], &hdop))
  {
    pvt->hdop = (float)hdop;
  }

  if (fix_q > 0U)
  {
    double lat = 0.0;
    double lon = 0.0;
    if (parse_coord(fields[2], fields[3], false, &lat) &&
        parse_coord(fields[4], fields[5], true, &lon))
    {
      pvt->lat_deg = lat;
      pvt->lon_deg = lon;
      pvt->pos_valid = true;
    }

    double alt = 0.0;
    if (parse_double_field(fields[9], &alt))
    {
      pvt->alt_m = alt;
      pvt->alt_valid = true;
    }

    if (nfields > 11U)
    {
      double sep = 0.0;
      if (parse_double_field(fields[11], &sep))
      {
        pvt->geoid_sep_m = sep;
      }
    }
  }
  else
  {
    pvt->pos_valid = false;
    pvt->alt_valid = false;
  }

  return true;
}

static bool is_sentence_type(const char *talker_and_type, const char *type3)
{
  size_t len = strlen(talker_and_type);
  if (len < 3U)
  {
    return false;
  }
  return (strncmp(talker_and_type + (len - 3U), type3, 3U) == 0);
}

static bool process_line(gnss_nmea_parser_t *parser)
{
  size_t body_end = 0U;
  if (!verify_checksum(parser->line, parser->line_len, &body_end))
  {
    parser->checksum_errors++;
    return false;
  }

  parser->line[body_end] = '\0';
  char *fields[NMEA_MAX_FIELDS];
  size_t nfields = split_fields(parser->line + 1, fields, NMEA_MAX_FIELDS);
  if (nfields == 0U)
  {
    return false;
  }

  bool updated = false;
  if (is_sentence_type(fields[0], "RMC"))
  {
    updated = parse_rmc(fields, nfields, &parser->pvt);
  }
  else if (is_sentence_type(fields[0], "GGA"))
  {
    updated = parse_gga(fields, nfields, &parser->pvt);
  }

  if (updated)
  {
    parser->valid_sentences++;
  }
  return updated;
}

void gnss_nmea_init(gnss_nmea_parser_t *parser)
{
  if (parser == NULL)
  {
    return;
  }
  memset(parser, 0, sizeof(*parser));
}

bool gnss_nmea_feed_byte(gnss_nmea_parser_t *parser, uint8_t byte)
{
  if (parser == NULL)
  {
    return false;
  }

  char c = (char)byte;
  if (c == '$')
  {
    parser->line[0] = '$';
    parser->line_len = 1U;
    parser->in_sentence = true;
    return false;
  }

  if (!parser->in_sentence)
  {
    return false;
  }

  if ((c == '\r') || (c == '\n'))
  {
    parser->in_sentence = false;
    bool updated = process_line(parser);
    parser->line_len = 0U;
    return updated;
  }

  if (parser->line_len < (GNSS_NMEA_LINE_MAX - 1U))
  {
    parser->line[parser->line_len++] = c;
    return false;
  }

  /* Line overflow: drop current sentence cleanly */
  parser->in_sentence = false;
  parser->line_len = 0U;
  parser->checksum_errors++;
  return false;
}

size_t gnss_nmea_feed_buffer(gnss_nmea_parser_t *parser,
                             const uint8_t *data, size_t len)
{
  if ((parser == NULL) || (data == NULL))
  {
    return 0U;
  }

  size_t count = 0U;
  for (size_t i = 0U; i < len; i++)
  {
    if (gnss_nmea_feed_byte(parser, data[i]))
    {
      count++;
    }
  }
  return count;
}

void gnss_nmea_get_pvt(const gnss_nmea_parser_t *parser, gnss_pvt_t *out)
{
  if ((parser == NULL) || (out == NULL))
  {
    return;
  }
  *out = parser->pvt;
}
