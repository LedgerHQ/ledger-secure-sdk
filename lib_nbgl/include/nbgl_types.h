/**
 * @file nbgl_types.h
 * @brief common types for Graphical Library
 *
 */

#ifndef NBGL_TYPES_H
#define NBGL_TYPES_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "app_config.h"
#include "bolos_target.h"

/*********************
 *      DEFINES
 *********************/
/**
 * Screen dimensions, icon sizes, font metrics and layout constants per device.
 *
 * | Device | Screen (W×H) | `SMALL_ICON_SIZE` | `LARGE_ICON_SIZE` |
 * |--------|:------------:|:--------------------:|:--------------------:|
 * | Stax   | 400×672      | 32 px                | 64 px                |
 * | Flex   | 480×600      | 40 px                | 64 px                |
 * | Apex   | 300×400      | 24 px                | 48 px                |
 * | Nano   | 128×64       | —                    | —                    |
 *
 * `SMALL_ICON_SIZE` is used for icons in lists, choice pages, and address-book items.
 * `LARGE_ICON_SIZE` is used for the centered app icon on the Home page and on the
 * first/last pages of a review flow.
 * On Nano devices, glyphs are typically 14×14 px — there is no fixed SMALL/LARGE convention.
 */
#ifdef SCREEN_SIZE_WALLET
#if defined(TARGET_STAX)
#define SCREEN_WIDTH        400
#define SCREEN_HEIGHT       672
#define SMALL_ICON_SIZE     32
#define LARGE_ICON_SIZE     64
// height of the smallest used font
#define SMALL_FONT_HEIGHT   24
// radius of circle used for controls (buttons)
#define COMMON_RADIUS       40
// radius for small buttons
#define SMALL_BUTTON_RADIUS 32
// HW vertical alignment
#define VERTICAL_ALIGNMENT  4
// Number of color bits
#define NB_COLOR_BITS       4
#elif defined(TARGET_FLEX)
#define SCREEN_WIDTH        480
#define SCREEN_HEIGHT       600
#define SMALL_ICON_SIZE     40
#define LARGE_ICON_SIZE     64
// height of the smallest used font
#define SMALL_FONT_HEIGHT   28
// radius of circle used for controls (buttons)
#define COMMON_RADIUS       44
// radius for small buttons
#define SMALL_BUTTON_RADIUS 32
// HW vertical alignment
#define VERTICAL_ALIGNMENT  4
// Number of color bits
#define NB_COLOR_BITS       4
#elif defined(TARGET_APEX) || defined(TARGET_APOLLO)
#define SCREEN_WIDTH        300
#define SCREEN_HEIGHT       400
#define SMALL_ICON_SIZE     24
#define LARGE_ICON_SIZE     48
// height of the smallest used font
#define SMALL_FONT_HEIGHT   18
// radius of corners used for controls (buttons)
#define COMMON_RADIUS       28
// radius for small buttons
#define SMALL_BUTTON_RADIUS 20
// HW vertical alignment
#define VERTICAL_ALIGNMENT  8
// Number of color bits
#define NB_COLOR_BITS       1
#elif defined(TARGET_APOLLO)
#define SCREEN_WIDTH        300
#define SCREEN_HEIGHT       400
#define SMALL_ICON_SIZE     24
#define LARGE_ICON_SIZE     48
// height of the smallest used font
#define SMALL_FONT_HEIGHT   18
// radius of corners used for controls (buttons)
#define COMMON_RADIUS       28
// radius for small buttons
#define SMALL_BUTTON_RADIUS 20
// HW vertical alignment
#define VERTICAL_ALIGNMENT  8
// Number of color bits
#define NB_COLOR_BITS       1
#endif  // TARGETS
#else   // SCREEN_SIZE_WALLET
#define SCREEN_WIDTH       128
#define SCREEN_HEIGHT      64
// height of the smallest used font
#define SMALL_FONT_HEIGHT  11
// HW vertical alignment
#define VERTICAL_ALIGNMENT 1
// Number of color bits
#define NB_COLOR_BITS      1
#endif  // SCREEN_SIZE_WALLET

/**
 * No transformation
 *
 */
#define NO_TRANSFORMATION 0

/**
 * Vertical mirroring when rendering bitmap
 *
 */
#define VERTICAL_MIRROR 0x2

/**
 * Rotation 90 degrees clockwise when rendering bitmap
 *
 */
#define ROTATE_90_CLOCKWISE 0x4

/**
 * Code to be used for color map when not used
 *
 */
#define INVALID_COLOR_MAP 0x0

#define NBGL_LOWER_ALIGN(__y) ((__y) & ~(VERTICAL_ALIGNMENT - 1))
#define NBGL_UPPER_ALIGN(__y) (((__y) + VERTICAL_ALIGNMENT - 1) & ~(VERTICAL_ALIGNMENT - 1))

/**********************
 *      TYPEDEFS
 **********************/
#ifndef MIN
#define MIN(x, y) ((x) < (y) ? (x) : (y))
#endif
#ifndef MAX
#define MAX(x, y) ((x) > (y) ? (x) : (y))
#endif

#ifdef LINUX_SIMU
#define PACKED__
#else  // LINUX_SIMU
#define PACKED__ __attribute__((packed))
#endif  // LINUX_SIMU
#ifdef BICOLOR_MODE

typedef enum {
    BLACK      = 0,
    DARK_GRAY  = 0,
    LIGHT_GRAY = 0,
    WHITE      = 3
} color_t;

#else

typedef enum {
    BLACK = 0,
    DARK_GRAY,
    LIGHT_GRAY,
    WHITE,
    NB_NBGL_COLOR
} color_t;

#endif

/**
 * @brief All types of graphical objects.
 *
 */
typedef enum {
    SCREEN,          ///< Main screen
    CONTAINER,       ///< Empty container
    IMAGE,           ///< Bitmap (y and height must be multiple of 4 on Stax)
    LINE,            ///< Vertical or Horizontal line
    TEXT_AREA,       ///< Area to contain text line(s)
    BUTTON,          ///< Rounded rectangle button with icon and/or text
    SWITCH,          ///< Switch to turn on/off something
    PAGE_INDICATOR,  ///< horizontal bar to indicate position within pages
    PROGRESS_BAR,    ///< horizontal bar to indicate progression of something (between 0% and 100%)
    RADIO_BUTTON,    ///< Indicator to inform whether something is on or off
    QR_CODE,         ///< QR Code
    KEYBOARD,        ///< Keyboard
    KEYPAD,          ///< Keypad
    SPINNER,         ///< Spinner
    IMAGE_FILE,      ///< Image file (with Ledger compression)
    TEXT_ENTRY,      ///< area for entered text, only for Nanos
    MASK_CONTROL,    ///< OS-specific object to enable/disable masked area
    NB_OBJ_TYPES
} nbgl_obj_type_t;

/**
 * @brief All types of alignments.
 *
 */
typedef enum {
    NO_ALIGNMENT,  ///< used when parent container layout is used
    TOP_LEFT,
    TOP_MIDDLE,
    TOP_RIGHT,
    MID_LEFT,
    CENTER,
    MID_RIGHT,
    BOTTOM_LEFT,
    BOTTOM_MIDDLE,
    BOTTOM_RIGHT,
    LEFT_TOP,      ///< on outside left
    LEFT_BOTTOM,   ///< on outside left
    RIGHT_TOP,     ///< on outside right
    RIGHT_BOTTOM,  ///< on outside right
} nbgl_aligment_t;

/**
 * @brief to represent a boolean state.
 */
typedef enum {
    OFF_STATE,
    ON_STATE
} nbgl_state_t;

/**
 * @brief Directions for layout or lines
 *
 */
typedef enum {
    VERTICAL,   ///< from top to bottom
    HORIZONTAL  ///< from left to right
} nbgl_direction_t;

/**
 * @brief possible styles for text area border
 *
 */
typedef enum {
    NO_STYLE,  ///< no border
#ifdef SCREEN_SIZE_NANO
    INVERTED_COLORS  ///< Inverted background and rounded corners, only for @ref TEXT_AREA
#endif               // SCREEN_SIZE_NANO
} nbgl_style_t;

/**
 * @brief possible modes for QR Code
 * @note if text len <= 114 chars, V4 can be used, otherwise use V10
 *
 */
typedef enum {
    QRCODE_V4 = 0,   ///< QRCode V4, can encode text len up to 62 chars, display size = 264*264
    QRCODE_V10,      ///< QRCode V10, can encode text len up to 1500 chars, display size = 228*228
    QRCODE_V4_SMALL  ///< QRCode V4, can encode text len up to 1500 chars, display size = 132*132
} nbgl_qrcode_version_t;

/**
 * @brief the 2 possible states of a finger on the Touchscreen
 *
 */
typedef enum {
    RELEASED,  ///< the finger has been released from the screen
    PRESSED,   ///< the finger is currently pressing the screen
} nbgl_touchState_t;

/**
 * @brief Hardware powered detected swipe states
 */
typedef enum {
    HARDWARE_SWIPE_UP,
    HARDWARE_SWIPE_DOWN,
    HARDWARE_SWIPE_RIGHT,
    HARDWARE_SWIPE_LEFT,
    NO_HARDWARE_SWIPE,
} nbgl_hardwareSwipe_t;

/**
 * @brief The different types of Touchscreen events
 *
 */
typedef enum {
    TOUCHED,  ///< corresponding to an object touched and released at least SHORT_TOUCH_DURATION ms
              ///< later but less than LONG_TOUCH_DURATION ms
    LONG_TOUCHED,  ///< corresponding to an object touched and released at least LONG_TOUCH_DURATION
                   ///< ms later.
    TOUCHING,      ///< corresponding to an object that is currently touched
    OUT_OF_TOUCH,  ///< corresponding to an object that was touched but that has lost the focus (the
                   ///< finger has moved)
    TOUCH_PRESSED,   ///< corresponding to an object that was not touched and where the finger has
                     ///< been pressed.
    TOUCH_RELEASED,  ///< corresponding to an object that was touched and where the finger has been
                     ///< released.
    SWIPED_UP,
    SWIPED_DOWN,
    SWIPED_RIGHT,
    SWIPED_LEFT,
    NB_TOUCH_TYPES
} nbgl_touchType_t;

/**
 * @brief Enum to represent the number of bits per pixel (BPP)
 *
 */
typedef enum {
    NBGL_BPP_1 = 0,  ///< 1 bit per pixel
    NBGL_BPP_2,      ///< 2 bits per pixel
    NBGL_BPP_4,      ///< 4 bits per pixel
    NB_NBGL_BPP,     ///< Number of NBGL_BPP enums
} nbgl_bpp_t;

/**
 * @brief Enum to represent the compression
 *
 */
typedef enum {
    NBGL_NO_COMPRESSION = 0,  ///< no compression, raw data
    NBGL_GZLIB_COMPRESSION,   ///< gzlib compression
    NBGL_RLE_COMPRESSION,     ///< RLE compression
    NB_NBGL_COMPRESSION       ///< Number of NBGL_COMPRESSION enums
} nbgl_compression_t;

/**
 * @brief size of gzlib uncompression buffer in bytes
 *
 */
#define GZLIB_UNCOMPRESSED_CHUNK 2049

/**
 * @brief Represents a rectangle area of the screen
 *
 */
typedef struct PACKED__ nbgl_area_s {
    int16_t x0;  ///< horizontal position of the upper left point of the area (signed int allow for
                 ///< out of screen rendering)
    int16_t y0;  ///< vertical position of the upper left point of the area (signed int allow for
                 ///< out of screen rendering)
    uint16_t   width;            ///< width of the area, in pixels
    uint16_t   height;           ///< height of the area, in pixels
    color_t    backgroundColor;  ///< color (usually background) to be applied
    nbgl_bpp_t bpp;              ///< bits per pixel for this area
} nbgl_area_t;

/**
 * @brief different modes of refresh for @ref nbgl_refreshSpecial()
 *
 */
typedef enum {
    FULL_COLOR_REFRESH,          ///< to be used for normal refresh
    FULL_COLOR_PARTIAL_REFRESH,  ///< to be used for small partial refresh (radio buttons, switches)
    FULL_COLOR_CLEAN_REFRESH,  ///< to be used for lock screen display (cleaner but longer refresh)
    BLACK_AND_WHITE_REFRESH,   ///< to be used for pure B&W area, when contrast is important
    BLACK_AND_WHITE_FAST_REFRESH,  ///< to be used for pure B&W area, when contrast is not priority
    INIT_REFRESH,                  ///< to be used to fully clear the screen in white
    NB_REFRESH_MODES
} nbgl_refresh_mode_t;

/**
 * @brief Post refresh modes
 *
 * - POST_REFRESH_FORCE_POWER_OFF
 *  Screen is powered off after refresh.
 *  Following refreshes will be slower, but less energy is consumed.
 *
 * - POST_REFRESH_FORCE_POWER_ON
 *   Screen is let powered on after refresh.
 *   Following refreshes will be faster, at the cost of more energy consumed.
 *
 * - POST_REFRESH_FORCE_POWER_ON_WITH_PIPELINE
 *   Same as POST_REFRESH_FORCE_POWER_ON, but with pipeline enabled.
 *   When using pipeline, refreshes are faster, but some constraints must be respected: successive
 *   draws & refreshes areas must not overlap.
 */
typedef enum nbgl_post_refresh_t {
    POST_REFRESH_FORCE_POWER_OFF,               ///< Force screen power off after refresh
    POST_REFRESH_FORCE_POWER_ON,                ///< Force screen power on after refresh
    POST_REFRESH_FORCE_POWER_ON_WITH_PIPELINE,  ///< Force screen power on and enable pipeline
    POST_REFRESH_KEEP_POWER_STATE,              ///< Keep state after refresh
} nbgl_post_refresh_t;

/**
 * @brief possible radius indexes for objects
 *
 */
typedef enum {
#ifdef SCREEN_SIZE_WALLET
    RADIUS_20_PIXELS = 0,
    RADIUS_28_PIXELS,
    RADIUS_32_PIXELS,
    RADIUS_40_PIXELS,
    RADIUS_44_PIXELS,
    RADIUS_MAX = RADIUS_44_PIXELS,
#else                        // SCREEN_SIZE_WALLET
    RADIUS_1_PIXEL = 0,  ///< 1 pixel
    RADIUS_3_PIXELS,     ///< 3 pixels
    RADIUS_MAX = RADIUS_3_PIXELS,
#endif                       // SCREEN_SIZE_WALLET
    RADIUS_0_PIXELS = 0xFF,  ///< no radius (square angle)
} nbgl_radius_t;

/**
 * @brief Represents the transformation to be applied on the bitmap before rendering
 * This is a bitfield using masks as @ref VERTICAL_MIRROR
 */
typedef uint8_t nbgl_transformation_t;

/**
 * @brief Represents the color_map to be used for 2BPP image, or the foreground color for 1BPP image
 * @note colors are encoded on 2 bits, so a 8 bits stores the 4 colors for a 2BPP image
 * @note not used for 4BPP image
 */
typedef uint8_t nbgl_color_map_t;

/**
 * @brief Represents all information about an icon
 *
 */
typedef struct PACKED__ nbgl_icon_details_s {
    uint16_t       width;   ///< width of the icon, in pixels
    uint16_t       height;  ///< height of the icon, in pixels
    nbgl_bpp_t     bpp;     ///< bits per pixel for this area
    bool           isFile;  ///< if true, the bitmap buffer contains an image file
    const uint8_t *bitmap;  ///< buffer containing pixel values
} nbgl_icon_details_t;

/**
 * @brief possible parsings of icons to create animation
 *
 */
typedef enum {
    LOOP_PARSING,           ///< 0, 1, 2, 0, 1, 2, ...
    BACK_AND_FORTH_PARSING  ///< 0, 1, 2, 1, 2, 0, ...
} nbgl_parsingType_t;

/**
 * @brief Represents all information about an animation (succession of icons)
 *
 */
typedef struct nbgl_animation_s {
    const nbgl_icon_details_t **icons;    ///< array of nbIcons pointers on icons
    uint8_t                     nbIcons;  ///< number of icons in icons array
    nbgl_parsingType_t          parsing;  // type of parsing of icons
    uint16_t                    delayMs;  ///< delay between 2 drawings
} nbgl_animation_t;

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* NBGL_TYPES_H */
