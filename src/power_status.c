/* Macrodeck: extra status for the PC app over Bluetooth.
 *   ...0002  1 byte : 1 = USB power connected (PC or wall charger), 0 = on battery
 *   ...0003  uint16 : battery voltage in millivolts (little-endian), sampled every 30 s
 * The app turns the voltage into an accurate % with a curve learned from this battery. */
#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <zephyr/device.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zmk/usb.h>

#define MD_UUID(n) BT_UUID_128_ENCODE(0x6d616372, 0x6f64, 0x6563, 0x6b00, n)

static struct bt_uuid_128 md_svc_uuid = BT_UUID_INIT_128(MD_UUID(0x000000000001));
static struct bt_uuid_128 md_pwr_uuid = BT_UUID_INIT_128(MD_UUID(0x000000000002));
static struct bt_uuid_128 md_mv_uuid = BT_UUID_INIT_128(MD_UUID(0x000000000003));

static const struct device *const md_batt = DEVICE_DT_GET(DT_CHOSEN(zmk_battery));
static uint16_t md_mv;

static void md_sample(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(md_work, md_sample);

static void md_sample(struct k_work *work) {
    struct sensor_value v;
    if (device_is_ready(md_batt) &&
        sensor_sample_fetch_chan(md_batt, SENSOR_CHAN_GAUGE_VOLTAGE) == 0 &&
        sensor_channel_get(md_batt, SENSOR_CHAN_GAUGE_VOLTAGE, &v) == 0) {
        md_mv = (uint16_t)(v.val1 * 1000 + v.val2 / 1000);
    }
    k_work_reschedule(&md_work, K_SECONDS(30));
}

static int md_init(void) {
    k_work_schedule(&md_work, K_SECONDS(3));
    return 0;
}
SYS_INIT(md_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);

static ssize_t md_read_power(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                             void *buf, uint16_t len, uint16_t offset) {
    uint8_t v = zmk_usb_is_powered() ? 1 : 0;
    return bt_gatt_attr_read(conn, attr, buf, len, offset, &v, sizeof(v));
}

static ssize_t md_read_mv(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                          void *buf, uint16_t len, uint16_t offset) {
    uint16_t v = sys_cpu_to_le16(md_mv);
    return bt_gatt_attr_read(conn, attr, buf, len, offset, &v, sizeof(v));
}

BT_GATT_SERVICE_DEFINE(macrodeck_power_svc,
    BT_GATT_PRIMARY_SERVICE(&md_svc_uuid),
    BT_GATT_CHARACTERISTIC(&md_pwr_uuid.uuid, BT_GATT_CHRC_READ, BT_GATT_PERM_READ,
                           md_read_power, NULL, NULL),
    BT_GATT_CHARACTERISTIC(&md_mv_uuid.uuid, BT_GATT_CHRC_READ, BT_GATT_PERM_READ,
                           md_read_mv, NULL, NULL));
