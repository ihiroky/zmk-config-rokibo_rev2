#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "metrics.h"
#include "widgets.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define ROW_HEIGHT 16
#define ROW_COUNT 4
#define ROW_Y(row) (HEADER_HEIGHT + (row) * ROW_HEIGHT)
#define HALF (SCREEN_WIDTH / 2)

static const struct ips_metric *shown;
static size_t shown_count;
static lv_obj_t *values[ROW_COUNT * 2];

static lv_obj_t *make_metric(lv_obj_t *page, const struct ips_metric *metric, int x, int y) {
    const int width = metric->wide ? SCREEN_WIDTH : HALF;
    const int title_width = metric->wide ? 66 : 40;
    const int value_x = metric->wide ? 72 : 38;
    /* The last row is cut short by the edge of the screen and needs the smaller font. */
    const int height = MIN(ROW_HEIGHT - 1, SCREEN_HEIGHT - y);
    const lv_font_t *font =
        height < lv_font_get_line_height(FONT_NORMAL) ? FONT_SMALL : FONT_NORMAL;

    ips_make_cell(page, x + 4, y, title_width, height, FONT_SMALL, ALIGN_LEFT, COLOR_HEADING,
                  metric->title);
    return ips_make_cell(page, x + value_x, y, width - value_x - 4, height, font, ALIGN_RIGHT,
                         metric->color ? metric->color : COLOR_VALUE, "--");
}

void ips_metrics_create(lv_obj_t *page, const char *title, const struct ips_metric *metrics,
                        size_t count) {
    int row = 0;
    int column = 0;

    ips_make_title(page, title);
    shown = metrics;
    for (shown_count = 0; shown_count < count; shown_count++) {
        const struct ips_metric *metric = &metrics[shown_count];
        if (column == 2 || (column && metric->wide)) {
            row++;
            column = 0;
        }
        if (row == ROW_COUNT) {
            LOG_WRN("%s has no room for %s and later metrics", title, metric->title);
            break;
        }

        const int y = ROW_Y(row);
        if (column == 0 && row > 0) {
            ips_make_rule(page, 0, y - 1, SCREEN_WIDTH, 1);
        }
        if (column == 0 && !metric->wide) {
            ips_make_rule(page, HALF, y, 1, MIN(ROW_HEIGHT - 1, SCREEN_HEIGHT - y));
        }
        values[shown_count] = make_metric(page, metric, column * HALF, y);
        column = metric->wide ? 2 : column + 1;
    }
}

void ips_metrics_update(void) {
    for (size_t i = 0; i < shown_count; i++) {
        char text[32];
        bool known = shown[i].read(text, sizeof(text), shown[i].data);
        ips_set_text(values[i], known ? text : "--");
    }
}
