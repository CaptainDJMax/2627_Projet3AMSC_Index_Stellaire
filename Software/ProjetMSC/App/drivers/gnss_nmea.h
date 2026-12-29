#ifndef GNSS_NMEA_H
#define GNSS_NMEA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GNSS_NMEA_LINE_MAX 128U

typedef struct {
  uint16_t year;
  uint8_t  month;
  uint8_t  day;
  uint8_t  hour;
  uint8_t  minute;
  uint8_t  second;
  uint16_t millisecond;

  double   lat_deg;
  double   lon_deg;
  double   alt_m;
  double   geoid_sep_m;

  float    hdop;
  float    speed_knots;
  float    course_deg;

  uint8_t  fix_quality;
  uint8_t  num_sats;

  bool     time_valid;
  bool     date_valid;
  bool     pos_valid;
  bool     alt_valid;
} gnss_pvt_t;

typedef struct {
  char       line[GNSS_NMEA_LINE_MAX];
  size_t     line_len;
  bool       in_sentence;
  gnss_pvt_t pvt;
  uint32_t   valid_sentences;
  uint32_t   checksum_errors;
} gnss_nmea_parser_t;

void gnss_nmea_init(gnss_nmea_parser_t *parser);
bool gnss_nmea_feed_byte(gnss_nmea_parser_t *parser, uint8_t byte);
size_t gnss_nmea_feed_buffer(gnss_nmea_parser_t *parser,
                             const uint8_t *data, size_t len);
void gnss_nmea_get_pvt(const gnss_nmea_parser_t *parser, gnss_pvt_t *out);

#ifdef __cplusplus
}
#endif

#endif /* GNSS_NMEA_H */
