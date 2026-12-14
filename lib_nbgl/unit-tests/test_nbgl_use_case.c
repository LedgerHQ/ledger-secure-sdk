#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "unity.h"

#include "nbgl_use_case.h"
#include "nbgl_page.h"
#include "nbgl_layout_internal.h"
#include "os_io_seph_cmd.h"
#include "glyphs.h"

// Regression tests for V-149: when the value alias of a pair of a multi-page TAG_VALUE_CONFIRM is
// touched on a page other than the first one, the details shown in the modal must be the ones of
// the touched pair (and not the ones of a pair further in the list, or out of the list).
// Regression tests for V-293: an advanced review with a custom warning only made of the info field
// must display this warning page, and the review must only start once the user accepts it.
// Regression tests for V-295: an advanced review with custom review details must display a
// top-right button with the given icon on first and last pages, opening these review details.
// When a predefined warning is also given, it takes precedence over the custom fields.
// Regression tests for V-127: the keyboard must never write beyond entryBuffer[entryMaxLen],
// even when the suggestions callback leaves letter keys enabled.
// Regression tests for V-140: an info or a switch too tall to fit in a page must not make the
// automatic pagination spin forever, it must occupy its own page.
// Regression tests for V-407: a pair of the tag/value list of an alias too tall to fit in a page of
// its modal can't be displayed in full (no continuation page), so the review must be rejected when
// started (fail closed) instead of truncating its value.
// Regression tests for V-408: a value needing more pages than UINT8_MAX in the "More" details
// modal can't be displayed in full (its end is never reachable), so the review must be rejected
// when started (fail closed) instead of silently cutting the value.
// Regression tests for V-142: in the threat/risk report modal, a long report URL must never lead
// to an out-of-bounds header string, nor to a QR Code encoding a truncated URL.
// Regression tests for V-298: when an INFOS_LIST with extensions is automatically paginated in a
// generic content, every page must keep the extensions, and touching the alias of an info on any
// page must display the full value of this info (and not of an info of another page).
// Regression tests for V-284: an address needing more pages than the address confirmation can
// hold must be rejected (fail closed) instead of being confirmable while truncated.

// number of pairs of the TAG_VALUE_CONFIRM list
#define NB_PAIRS            12
#define CONFIRMATION_TOKEN  0x31
// height of every text, giving a realistic number of pairs per page
#define TEXT_HEIGHT         32
#define CANCEL_TOKEN        0x72
#define NO_MODAL_TEXT_DRAWN NULL
// height of TALL_TEXT, higher than any screen
#define TALL_TEXT_HEIGHT    2000

// ============================================================================
// Glyphs
// ============================================================================

const nbgl_icon_details_t C_Check_Circle_64px;
const nbgl_icon_details_t C_Chevron_40px;
const nbgl_icon_details_t C_Denied_Circle_64px;
const nbgl_icon_details_t C_Important_Circle_64px;
const nbgl_icon_details_t C_Info_40px;
const nbgl_icon_details_t C_Mini_Push_40px;
const nbgl_icon_details_t C_Privacy_40px;
const nbgl_icon_details_t C_QRCode_40px;
const nbgl_icon_details_t C_Search_40px;
const nbgl_icon_details_t C_Warning_40px;
const nbgl_icon_details_t C_Warning_64px;

// ============================================================================
// NBGL page stubs: memorize the last drawn generic page
// ============================================================================

static nbgl_layoutTouchCallback_t page_callback;
static nbgl_pageNavigationInfo_t  page_nav;
static nbgl_pageContent_t         page_content;
static int                        page_dummy;

nbgl_page_t *nbgl_pageDrawGenericContent(nbgl_layoutTouchCallback_t       onActionCallback,
                                         const nbgl_pageNavigationInfo_t *nav,
                                         nbgl_pageContent_t              *content)
{
    page_callback = onActionCallback;
    memcpy(&page_nav, nav, sizeof(page_nav));
    memcpy(&page_content, content, sizeof(page_content));
    return (nbgl_page_t *) &page_dummy;
}

int nbgl_pageRelease(nbgl_page_t *page)
{
    (void) page;
    return 0;
}

// modal pages (the details of a TAG_VALUE_LIST_ALIAS alias) are only expected when this is true
static bool                       modal_pages_expected;
static nbgl_layoutTouchCallback_t modal_callback;
static nbgl_pageNavigationInfo_t  modal_nav;
static nbgl_pageContent_t         modal_content;

nbgl_page_t *nbgl_pageDrawGenericContentExt(nbgl_layoutTouchCallback_t       onActionCallback,
                                            const nbgl_pageNavigationInfo_t *nav,
                                            nbgl_pageContent_t              *content,
                                            bool                             modal)
{
    (void) modal;
    if (!modal_pages_expected) {
        TEST_FAIL_MESSAGE("unexpected call to nbgl_pageDrawGenericContentExt");
    }
    modal_callback = onActionCallback;
    memcpy(&modal_nav, nav, sizeof(modal_nav));
    memcpy(&modal_content, content, sizeof(modal_content));
    return (nbgl_page_t *) &page_dummy;
}

nbgl_page_t *nbgl_pageDrawConfirmation(nbgl_layoutTouchCallback_t                onActionCallback,
                                       const nbgl_pageConfirmationDescription_t *info)
{
    (void) onActionCallback;
    (void) info;
    TEST_FAIL_MESSAGE("unexpected call to nbgl_pageDrawConfirmation");
    return NULL;
}

// info pages (the status pages) are only expected when this is true
static bool                             info_page_expected;
static nbgl_layoutTouchCallback_t       info_callback;
static nbgl_screenTickerConfiguration_t info_ticker;
static nbgl_pageInfoDescription_t       info_page;

nbgl_page_t *nbgl_pageDrawInfo(nbgl_layoutTouchCallback_t              onActionCallback,
                               const nbgl_screenTickerConfiguration_t *ticker,
                               const nbgl_pageInfoDescription_t       *info)
{
    if (!info_page_expected) {
        TEST_FAIL_MESSAGE("unexpected call to nbgl_pageDrawInfo");
    }
    info_callback = onActionCallback;
    memset(&info_ticker, 0, sizeof(info_ticker));
    if (ticker != NULL) {
        memcpy(&info_ticker, ticker, sizeof(info_ticker));
    }
    memcpy(&info_page, info, sizeof(info_page));
    return (nbgl_page_t *) &page_dummy;
}

// ============================================================================
// NBGL layout stubs: memorize the text content of the alias modal and the content of the warning
// page
// ============================================================================

static int                         layout_dummy;
static const char                 *modal_title;
static const char                 *modal_full_value;
static nbgl_layoutTouchCallback_t  layout_callback;
static const nbgl_contentCenter_t *warning_center;
static const char                 *center_description;
static uint8_t                     warning_choice_token;
static bool                        warning_choice_drawn;
static const char                 *warning_title;
static const char                 *warning_accept_text;

nbgl_layout_t *nbgl_layoutGet(const nbgl_layoutDescription_t *description)
{
    layout_callback = description->onActionCallback;
    return (nbgl_layout_t *) &layout_dummy;
}

int nbgl_layoutAddContentCenter(nbgl_layout_t *layout, const nbgl_contentCenter_t *info)
{
    (void) layout;
    warning_center     = info;
    center_description = info->description;
    warning_title      = info->title;
    return 0;
}

int nbgl_layoutAddChoiceButtons(nbgl_layout_t *layout, const nbgl_layoutChoiceButtons_t *info)
{
    (void) layout;
    warning_choice_token = info->token;
    warning_choice_drawn = true;
    warning_accept_text  = info->bottomText;
    return 0;
}

static const char                *modal_header_text;
static uint8_t                    nb_bars;
static uint8_t                    last_bar_token;
static const nbgl_icon_details_t *layout_top_right_icon;

int nbgl_layoutAddHeader(nbgl_layout_t *layout, const nbgl_layoutHeader_t *headerDesc)
{
    (void) layout;
    if (headerDesc->type == HEADER_BACK_AND_TEXT) {
        modal_header_text = headerDesc->backAndText.text;
    }
    return 0;
}

int nbgl_layoutAddTouchableBar(nbgl_layout_t *layout, const nbgl_layoutBar_t *barLayout)
{
    (void) layout;
    last_bar_token = barLayout->token;
    nb_bars++;
    return 0;
}

int nbgl_layoutAddSeparationLine(nbgl_layout_t *layout)
{
    (void) layout;
    return 0;
}

int nbgl_layoutAddTopRightButton(nbgl_layout_t             *layout,
                                 const nbgl_icon_details_t *icon,
                                 uint8_t                    token,
                                 tune_index_e               tuneId)
{
    (void) layout;
    (void) token;
    (void) tuneId;
    layout_top_right_icon = icon;
    return 0;
}

int nbgl_layoutAddLeftContent(nbgl_layout_t *layout, const nbgl_layoutLeftContent_t *info)
{
    (void) layout;
    (void) info;
    return 0;
}

int nbgl_layoutAddTextContent(nbgl_layout_t *layout, nbgl_layoutTextContent_t *content)
{
    (void) layout;
    modal_title      = content->title;
    modal_full_value = content->descriptions[content->nbDescriptions - 1];
    return 0;
}

int nbgl_layoutDraw(nbgl_layout_t *layout)
{
    (void) layout;
    return 0;
}

int nbgl_layoutRelease(nbgl_layout_t *layout)
{
    (void) layout;
    return 0;
}

// Keyboard layout: memorize the key callback and the last key mask
static int                nb_keyboards;
static keyboardCallback_t kbd_callback;
static uint32_t           kbd_mask;

int nbgl_layoutAddKeyboard(nbgl_layout_t *layout, const nbgl_layoutKbd_t *kbdInfo)
{
    (void) layout;
    nb_keyboards++;
    kbd_callback = kbdInfo->callback;
    kbd_mask     = kbdInfo->keyMask;
    return 1;
}

int nbgl_layoutAddKeyboardContent(nbgl_layout_t *layout, nbgl_layoutKeyboardContent_t *content)
{
    (void) layout;
    (void) content;
    return 2;
}

int nbgl_layoutUpdateKeyboard(nbgl_layout_t *layout,
                              uint8_t        index,
                              uint32_t       keyMask,
                              bool           updateCasing,
                              keyboardCase_t casing)
{
    (void) layout;
    (void) index;
    (void) updateCasing;
    (void) casing;
    kbd_mask = keyMask;
    return 0;
}

int nbgl_layoutUpdateKeyboardContent(nbgl_layout_t *layout, nbgl_layoutKeyboardContent_t *content)
{
    (void) layout;
    (void) content;
    return 0;
}

// Keypad layout: memorize the key callback and the last displayed digits
static int                nb_keypads;
static keyboardCallback_t keypad_callback;
static const char        *keypad_text;

int nbgl_layoutAddKeypad(nbgl_layout_t *layout, keyboardCallback_t callback, bool shuffled)
{
    (void) layout;
    (void) shuffled;
    nb_keypads++;
    keypad_callback = callback;
    return 0;
}

int nbgl_layoutAddKeypadContent(nbgl_layout_t *layout,
                                const char    *title,
                                bool           hidden,
                                uint8_t        nbDigits,
                                const char    *text)
{
    (void) layout;
    (void) title;
    (void) hidden;
    (void) nbDigits;
    keypad_text = text;
    return 0;
}

int nbgl_layoutUpdateKeypad(nbgl_layout_t *layout,
                            uint8_t        index,
                            bool           enableValidate,
                            bool           enableBackspace,
                            bool           enableDigits)
{
    (void) layout;
    (void) index;
    (void) enableValidate;
    (void) enableBackspace;
    (void) enableDigits;
    return 0;
}

int nbgl_layoutUpdateKeypadContent(nbgl_layout_t *layout,
                                   bool           hidden,
                                   uint8_t        nbActiveDigits,
                                   const char    *text)
{
    (void) layout;
    (void) hidden;
    (void) nbActiveDigits;
    keypad_text = text;
    return 0;
}

// Footer layout: only used as empty space in the security report
int nbgl_layoutAddExtendedFooter(nbgl_layout_t *layout, const nbgl_layoutFooter_t *footerDesc)
{
    (void) layout;
    (void) footerDesc;
    return 0;
}

// QR Code layout: memorize the encoded URL
static const char *qrcode_url;

int nbgl_layoutAddQRCode(nbgl_layout_t *layout, const nbgl_layoutQRCode_t *info)
{
    (void) layout;
    qrcode_url = info->url;
    return 0;
}

// Layout functions used by the other use cases, not exercised here
#define UNUSED_LAYOUT_FUNC(name, ...)                              \
    int nbgl_layout##name(__VA_ARGS__)                             \
    {                                                              \
        TEST_FAIL_MESSAGE("unexpected call to nbgl_layout" #name); \
        return -1;                                                 \
    }

UNUSED_LAYOUT_FUNC(AddFooter,
                   nbgl_layout_t *layout,
                   const char    *text,
                   uint8_t        token,
                   tune_index_e   tuneId)
UNUSED_LAYOUT_FUNC(AddSpinner,
                   nbgl_layout_t *layout,
                   const char    *text,
                   const char    *subText,
                   uint8_t        initPosition)
UNUSED_LAYOUT_FUNC(UpdateSpinner,
                   nbgl_layout_t *layout,
                   const char    *text,
                   const char    *subText,
                   uint8_t        position)

// ============================================================================
// NBGL fonts/screen and OS stubs: every text fits on a single line, except LONG_VALUE,
// WIDER_IN_BOLD in the small bold font, and TALL_TEXT
// ============================================================================

// a text too tall to fit in a page, whatever the font
static const char TALL_TEXT[] = "too tall to fit in a page";
// a value too long to fit in a review page
static const char LONG_VALUE[] = "long value";
#define LONG_VALUE_NB_LINES (NB_MAX_LINES_IN_REVIEW + 5)
// a value fitting in a single line in the regular font, but on 2 lines in the small bold font
static const char WIDER_IN_BOLD[] = "wider in bold";
// a value filling a page of the modal of an alias list, with a tag on a single line: the pair fits
// alone in the page, but it can't share it with another pair
static const char PAGE_VALUE[] = "page value";
#define PAGE_VALUE_NB_LINES                                                                 \
    ((TAG_VALUE_AREA_HEIGHT - 1 - PRE_TAG_VALUE_MARGIN - TEXT_HEIGHT - TAG_VALUE_INTERVALE) \
     / TEXT_HEIGHT)
// a value one line too tall to fit in a page of the modal of an alias list
static const char PAGE_VALUE_PLUS_ONE[] = "page value plus one";
// a value fitting in a single line in the small fonts, but on 3 lines in the large font
static const char TALLER_IN_LARGE[] = "taller in large";
// a tag of the height set by the test, to fill a page to the pixel
static const char CUSTOM_HEIGHT_TAG[] = "custom height tag";
static uint16_t   custom_tag_height;
// a value displayed in many pages of the "More" details modal. Any text starting in it is split in
// lines of a number of chars depending on the font, like real fonts (fewer chars in bold)
#define MORE_VALUE_LEN        1500
// number of chars per line in the small bold font, used by the "More" details modal
#define BOLD_CHARS_PER_LINE   20
// number of chars of a full page of the "More" details modal
#define DETAILS_PAGE_CHARS    (NB_MAX_LINES_IN_DETAILS * BOLD_CHARS_PER_LINE)
// number of chars between the starts of 2 consecutive pages of the "More" details modal, for a
// value without '\n' displayed without wrapping: the last 3 chars of a page are replaced by "..."
// and displayed again at the beginning of the next page
#define DETAILS_PAGE_ADVANCE  (DETAILS_PAGE_CHARS - 3)
// length of a value without '\n' displayed in exactly UINT8_MAX pages of the "More" details modal
#define MAX_DETAILS_VALUE_LEN ((UINT8_MAX - 1) * DETAILS_PAGE_ADVANCE + DETAILS_PAGE_CHARS)
#define MORE_VALUE_SIZE       (MAX_DETAILS_VALUE_LEN + DETAILS_PAGE_CHARS + 1)
static char MORE_VALUE[MORE_VALUE_SIZE];

static bool isInMoreValue(const char *text)
{
    return (text >= MORE_VALUE) && (text < &MORE_VALUE[MORE_VALUE_SIZE]);
}

// fills MORE_VALUE with a value of the given length, made of 'A' chars
static void setMoreValue(uint16_t len)
{
    memset(MORE_VALUE, 'A', len);
    MORE_VALUE[len] = '\0';
}

static uint16_t getNbCharsPerLine(nbgl_font_id_e fontId)
{
    if (fontId == SMALL_BOLD_FONT) {
        return BOLD_CHARS_PER_LINE;
    }
    if (fontId == SMALL_REGULAR_FONT) {
        return 24;
    }
    return 18;
}

static uint16_t getTextNbLines(nbgl_font_id_e fontId, const char *text)
{
    if (text == NULL) {
        return 1;
    }
    if (isInMoreValue(text)) {
        uint16_t nbChars = getNbCharsPerLine(fontId);
        return (strlen(text) + nbChars - 1) / nbChars;
    }
    if (text == TALL_TEXT) {
        return TALL_TEXT_HEIGHT / TEXT_HEIGHT;
    }
    if (strcmp(text, LONG_VALUE) == 0) {
        return LONG_VALUE_NB_LINES;
    }
    if (strcmp(text, PAGE_VALUE) == 0) {
        return PAGE_VALUE_NB_LINES;
    }
    if (strcmp(text, PAGE_VALUE_PLUS_ONE) == 0) {
        return PAGE_VALUE_NB_LINES + 1;
    }
    if ((strcmp(text, WIDER_IN_BOLD) == 0) && (fontId == SMALL_BOLD_FONT)) {
        return 2;
    }
    if ((strcmp(text, TALLER_IN_LARGE) == 0) && (fontId == LARGE_MEDIUM_FONT)) {
        return 3;
    }
    return 1;
}

uint8_t nbgl_getFontLineHeight(nbgl_font_id_e fontId)
{
    (void) fontId;
    return TEXT_HEIGHT;
}

uint16_t nbgl_getTextHeightInWidth(nbgl_font_id_e fontId,
                                   const char    *text,
                                   uint16_t       maxWidth,
                                   bool           wrapping)
{
    (void) maxWidth;
    (void) wrapping;
    if (text == CUSTOM_HEIGHT_TAG) {
        return custom_tag_height;
    }
    return getTextNbLines(fontId, text) * TEXT_HEIGHT;
}

uint16_t nbgl_getTextNbLinesInWidth(nbgl_font_id_e fontId,
                                    const char    *text,
                                    uint16_t       maxWidth,
                                    bool           wrapping)
{
    (void) maxWidth;
    (void) wrapping;
    return getTextNbLines(fontId, text);
}

bool nbgl_getTextMaxLenInNbLines(nbgl_font_id_e fontId,
                                 const char    *text,
                                 uint16_t       maxWidth,
                                 uint16_t       maxNbLines,
                                 uint16_t      *len,
                                 bool           wrapping)
{
    (void) maxWidth;
    (void) wrapping;
    *len = strlen(text);
    if (isInMoreValue(text) && (*len > (maxNbLines * getNbCharsPerLine(fontId)))) {
        *len = maxNbLines * getNbCharsPerLine(fontId);
    }
    return true;
}

// number of pages returned by nbgl_getTextNbPagesInWidth(), reset to 1 for every test
static uint8_t nb_text_pages;

uint8_t nbgl_getTextNbPagesInWidth(nbgl_font_id_e fontId,
                                   const char    *text,
                                   uint8_t        nbLinesPerPage,
                                   uint16_t       maxWidth)
{
    (void) fontId;
    (void) text;
    (void) nbLinesPerPage;
    (void) maxWidth;
    return nb_text_pages;
}

void nbgl_textReduceOnNbLines(nbgl_font_id_e fontId,
                              const char    *origText,
                              uint16_t       maxWidth,
                              uint8_t        nbLines,
                              char          *reducedText,
                              uint16_t       reducedTextLen)
{
    (void) fontId;
    (void) maxWidth;
    (void) nbLines;
    snprintf(reducedText, reducedTextLen, "%s", origText);
}

void nbgl_refresh(void) {}

void nbgl_refreshSpecial(nbgl_refresh_mode_t mode)
{
    (void) mode;
}

void nbgl_refreshSpecialWithPostRefresh(nbgl_refresh_mode_t mode, nbgl_post_refresh_t post_refresh)
{
    (void) mode;
    (void) post_refresh;
}

void nbgl_screenRedraw(void) {}

int os_io_seph_cmd_piezo_play_tune(tune_index_e tune_index)
{
    (void) tune_index;
    return 0;
}

// ============================================================================
// Test data: a TAG_VALUE_CONFIRM list of NB_PAIRS pairs, all with a value alias, either given as
// an array or through a callback. The array is allocated with its exact size, so that any access
// beyond the list is caught by the address sanitizer.
// ============================================================================

static char                    items[NB_PAIRS][16];
static char                    aliases[NB_PAIRS][16];
static char                    full_values[NB_PAIRS][16];
static nbgl_contentValueExt_t  extensions[NB_PAIRS];
static nbgl_contentTagValue_t *pairs;
static nbgl_content_t          content;
static nbgl_genericContents_t  contents;
// index of the first pair to get with the callback (startIndex of the list)
static uint8_t callbackBase;
// index (relative to callbackBase) of the pair not provided by the callback, -1 if none
static int missingPair;
// number of times the missing pair is still provided before the callback returns NULL for it
static int nbCallsBeforeMissing;

static int nb_rejects;

static void onReject(void)
{
    nb_rejects++;
}

static int  nb_choices;
static bool last_choice;

static void onChoice(bool confirm)
{
    nb_choices++;
    last_choice = confirm;
}

static nbgl_contentTagValue_t *getPair(uint8_t pairIndex)
{
    TEST_ASSERT_GREATER_OR_EQUAL_UINT8(callbackBase, pairIndex);
    TEST_ASSERT_LESS_THAN_UINT8(NB_PAIRS, pairIndex - callbackBase);
    if ((pairIndex - callbackBase) == missingPair) {
        if (nbCallsBeforeMissing == 0) {
            return NULL;
        }
        nbCallsBeforeMissing--;
    }
    return &pairs[pairIndex - callbackBase];
}

// Builds the list, each page containing at most maxPairsInPage pairs (forced with forcePageStart)
static void buildList(uint8_t maxPairsInPage, bool withCallback)
{
    memset(pairs, 0, NB_PAIRS * sizeof(nbgl_contentTagValue_t));
    for (uint8_t i = 0; i < NB_PAIRS; i++) {
        pairs[i].item           = items[i];
        pairs[i].value          = aliases[i];
        pairs[i].extension      = &extensions[i];
        pairs[i].aliasValue     = 1;
        pairs[i].forcePageStart = ((i % maxPairsInPage) == 0) ? 1 : 0;
    }

    memset(&content, 0, sizeof(content));
    content.type                                         = TAG_VALUE_CONFIRM;
    content.content.tagValueConfirm.tagValueList.nbPairs = NB_PAIRS;
    if (withCallback) {
        content.content.tagValueConfirm.tagValueList.pairs      = NULL;
        content.content.tagValueConfirm.tagValueList.callback   = getPair;
        content.content.tagValueConfirm.tagValueList.startIndex = callbackBase;
    }
    else {
        content.content.tagValueConfirm.tagValueList.pairs = pairs;
    }
    content.content.tagValueConfirm.confirmationText  = "Confirm";
    content.content.tagValueConfirm.confirmationToken = CONFIRMATION_TOKEN;
    content.content.tagValueConfirm.cancelText        = "Cancel";
    content.content.tagValueConfirm.cancelToken       = CANCEL_TOKEN;

    contents.callbackCallNeeded = false;
    contents.contentsList       = &content;
    contents.nbContents         = 1;
}

static int nb_status_quits;

void setUp(void)
{
    memset(&page_content, 0, sizeof(page_content));
    memset(&page_nav, 0, sizeof(page_nav));
    page_callback         = NULL;
    modal_title           = NULL;
    modal_full_value      = NULL;
    layout_callback       = NULL;
    warning_center        = NULL;
    center_description    = NULL;
    qrcode_url            = NULL;
    warning_choice_token  = 0;
    warning_choice_drawn  = false;
    modal_header_text     = NULL;
    nb_bars               = 0;
    last_bar_token        = 0;
    layout_top_right_icon = NULL;
    modal_pages_expected  = false;
    modal_callback        = NULL;
    info_page_expected    = false;
    info_callback         = NULL;
    nb_status_quits       = 0;
    nb_choices            = 0;
    last_choice           = false;
    nb_rejects            = 0;
    callbackBase          = 0;
    missingPair           = -1;
    nbCallsBeforeMissing  = 0;
    nb_keyboards          = 0;
    kbd_callback          = NULL;
    kbd_mask              = 0;
    nb_keypads            = 0;
    keypad_callback       = NULL;
    keypad_text           = NULL;
    nb_text_pages         = 1;
    memset(&modal_nav, 0, sizeof(modal_nav));
    memset(&modal_content, 0, sizeof(modal_content));
    memset(&info_ticker, 0, sizeof(info_ticker));
    memset(&info_page, 0, sizeof(info_page));

    memset(extensions, 0, sizeof(extensions));
    for (uint8_t i = 0; i < NB_PAIRS; i++) {
        snprintf(items[i], sizeof(items[i]), "Item %d", i);
        snprintf(aliases[i], sizeof(aliases[i]), "Alias %d", i);
        snprintf(full_values[i], sizeof(full_values[i]), "Address %d", i);
        extensions[i].fullValue = full_values[i];
        extensions[i].aliasType = ENS_ALIAS;
    }
    pairs = malloc(NB_PAIRS * sizeof(nbgl_contentTagValue_t));
    TEST_ASSERT_NOT_NULL(pairs);
}

void tearDown(void)
{
    free(pairs);
    pairs = NULL;
}

// Returns the tag/value list of the currently drawn page (intermediate pages are drawn as
// TAG_VALUE_LIST, the last one as TAG_VALUE_CONFIRM)
static const nbgl_contentTagValueList_t *currentList(void)
{
    if (page_content.type == TAG_VALUE_CONFIRM) {
        return &page_content.tagValueConfirm.tagValueList;
    }
    TEST_ASSERT_EQUAL(TAG_VALUE_LIST, page_content.type);
    return &page_content.tagValueList;
}

// Touches the alias of the pair at the given index in the current page
static void touchAlias(uint8_t index)
{
    modal_title      = NULL;
    modal_full_value = NULL;
    page_callback(currentList()->token, index);
}

// Goes through all pages of the review and touches every alias, checking that the modal always
// shows the touched pair. On the last page, also touches an alias beyond the list.
static void checkAllAliases(uint8_t maxPairsInPage, bool withCallback)
{
    char    msg[64];
    uint8_t firstPairIdx = 0;
    uint8_t pageIdx      = 0;

    buildList(maxPairsInPage, withCallback);
    nbgl_useCaseGenericReview(&contents, "Reject", onReject);
    TEST_ASSERT_NOT_NULL(page_callback);

    while (true) {
        const nbgl_contentTagValueList_t *list = currentList();

        snprintf(msg,
                 sizeof(msg),
                 "max %d pairs/page, %s, page %d",
                 maxPairsInPage,
                 withCallback ? "callback" : "array",
                 pageIdx);
        TEST_ASSERT_GREATER_THAN_UINT8_MESSAGE(0, list->nbPairs, msg);
        TEST_ASSERT_LESS_OR_EQUAL_UINT8_MESSAGE(maxPairsInPage, list->nbPairs, msg);
        if (withCallback) {
            TEST_ASSERT_NULL_MESSAGE(list->pairs, msg);
            TEST_ASSERT_EQUAL_UINT8_MESSAGE(callbackBase + firstPairIdx, list->startIndex, msg);
        }
        else {
            TEST_ASSERT_EQUAL_PTR_MESSAGE(&pairs[firstPairIdx], list->pairs, msg);
        }

        for (uint8_t i = 0; i < list->nbPairs; i++) {
            touchAlias(i);
            TEST_ASSERT_EQUAL_STRING_MESSAGE(aliases[firstPairIdx + i], modal_title, msg);
            TEST_ASSERT_EQUAL_STRING_MESSAGE(full_values[firstPairIdx + i], modal_full_value, msg);
        }
        firstPairIdx += currentList()->nbPairs;

        if (page_content.type == TAG_VALUE_CONFIRM) {
            break;
        }
        pageIdx++;
        page_callback(page_nav.navWithButtons.navToken, pageIdx);
    }
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(NB_PAIRS, firstPairIdx, msg);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(page_nav.nbPages - 1, pageIdx, msg);

    // an alias beyond the end of the list shall not display anything
    touchAlias(currentList()->nbPairs);
    TEST_ASSERT_EQUAL_PTR_MESSAGE(NO_MODAL_TEXT_DRAWN, modal_title, msg);
    TEST_ASSERT_EQUAL_PTR_MESSAGE(NO_MODAL_TEXT_DRAWN, modal_full_value, msg);
}

// ============================================================================
// Tests
// ============================================================================

void test_alias_shows_touched_pair_on_every_page(void)
{
    // from 1 pair per page up to as many pairs as fit in a page
    for (uint8_t maxPairsInPage = 1; maxPairsInPage <= NB_PAIRS; maxPairsInPage++) {
        checkAllAliases(maxPairsInPage, false);
    }
}

void test_alias_shows_touched_pair_on_every_page_with_callback(void)
{
    // from 1 pair per page up to as many pairs as fit in a page
    for (uint8_t maxPairsInPage = 1; maxPairsInPage <= NB_PAIRS; maxPairsInPage++) {
        checkAllAliases(maxPairsInPage, true);
    }
}

// Starts a review on a single page, in which the second pair is an alias without extension, and
// checks that touching this alias does not display anything, while the other aliases still work
static void checkAliasWithoutExtension(bool withCallback)
{
    buildList(NB_PAIRS, withCallback);
    pairs[1].extension = NULL;
    nbgl_useCaseGenericReview(&contents, "Reject", onReject);
    TEST_ASSERT_GREATER_THAN_UINT8(2, currentList()->nbPairs);

    touchAlias(1);
    TEST_ASSERT_EQUAL_PTR(NO_MODAL_TEXT_DRAWN, modal_title);
    TEST_ASSERT_EQUAL_PTR(NO_MODAL_TEXT_DRAWN, modal_full_value);

    touchAlias(0);
    TEST_ASSERT_EQUAL_STRING(aliases[0], modal_title);
    TEST_ASSERT_EQUAL_STRING(full_values[0], modal_full_value);
    touchAlias(2);
    TEST_ASSERT_EQUAL_STRING(aliases[2], modal_title);
    TEST_ASSERT_EQUAL_STRING(full_values[2], modal_full_value);
}

void test_alias_shows_touched_pair_on_every_page_with_callback_base(void)
{
    // the callback must be called from startIndex, on every page and for every alias
    callbackBase = 50;
    for (uint8_t maxPairsInPage = 1; maxPairsInPage <= NB_PAIRS; maxPairsInPage++) {
        checkAllAliases(maxPairsInPage, true);
    }
}

void test_alias_shows_touched_pair_with_callback_base_at_uint8_limit(void)
{
    // the last pair is retrieved with callback(UINT8_MAX)
    callbackBase = UINT8_MAX + 1 - NB_PAIRS;
    checkAllAliases(NB_PAIRS, true);
}

void test_generic_review_is_rejected_on_callback_index_overflow(void)
{
    // the last pair would be retrieved with callback(UINT8_MAX + 1), wrapping to 0
    callbackBase = UINT8_MAX + 2 - NB_PAIRS;
    buildList(NB_PAIRS, true);
    nbgl_useCaseGenericReview(&contents, "Reject", onReject);
    TEST_ASSERT_EQUAL_INT(1, nb_rejects);
    TEST_ASSERT_NULL(page_callback);
}

void test_review_is_rejected_on_callback_index_overflow(void)
{
    callbackBase = UINT8_MAX + 2 - NB_PAIRS;
    buildList(NB_PAIRS, true);
    nbgl_useCaseReview(TYPE_TRANSACTION,
                       &content.content.tagValueConfirm.tagValueList,
                       &C_Warning_64px,
                       "Review",
                       NULL,
                       "Sign",
                       onChoice);
    TEST_ASSERT_EQUAL_INT(1, nb_choices);
    TEST_ASSERT_FALSE(last_choice);
    TEST_ASSERT_NULL(page_callback);
}

void test_generic_review_is_rejected_on_missing_callback_pair(void)
{
    buildList(NB_PAIRS, true);
    missingPair = 2;
    nbgl_useCaseGenericReview(&contents, "Reject", onReject);
    TEST_ASSERT_EQUAL_INT(1, nb_rejects);
    TEST_ASSERT_NULL(page_callback);
}

void test_review_is_rejected_on_missing_callback_pair(void)
{
    buildList(NB_PAIRS, true);
    missingPair = 2;
    nbgl_useCaseReview(TYPE_TRANSACTION,
                       &content.content.tagValueConfirm.tagValueList,
                       &C_Warning_64px,
                       "Review",
                       NULL,
                       "Sign",
                       onChoice);
    TEST_ASSERT_EQUAL_INT(1, nb_choices);
    TEST_ASSERT_FALSE(last_choice);
    TEST_ASSERT_NULL(page_callback);
}

void test_review_is_rejected_without_callback(void)
{
    buildList(NB_PAIRS, true);
    content.content.tagValueConfirm.tagValueList.callback = NULL;
    nbgl_useCaseReview(TYPE_TRANSACTION,
                       &content.content.tagValueConfirm.tagValueList,
                       &C_Warning_64px,
                       "Review",
                       NULL,
                       "Sign",
                       onChoice);
    TEST_ASSERT_EQUAL_INT(1, nb_choices);
    TEST_ASSERT_FALSE(last_choice);
    TEST_ASSERT_NULL(page_callback);
}

void test_review_is_displayed_when_callback_pair_is_missing_after_start(void)
{
    // the pair is only provided when the review is started
    buildList(1, true);
    missingPair          = 2;
    nbCallsBeforeMissing = 1;
    nbgl_useCaseGenericReview(&contents, "Reject", onReject);
    TEST_ASSERT_EQUAL_INT(0, nb_rejects);
    TEST_ASSERT_NOT_NULL(page_callback);
}

void test_page_shows_empty_pair_when_callback_pair_is_missing_while_drawing(void)
{
    const nbgl_contentTagValueList_t *list;

    buildList(3, true);
    nbgl_useCaseGenericReview(&contents, "Reject", onReject);
    TEST_ASSERT_NOT_NULL(page_callback);

    // the second pair of the first page is no longer provided, the following one still is
    missingPair = 1;
    list        = currentList();
    TEST_ASSERT_EQUAL_UINT8(3, list->nbPairs);
    TEST_ASSERT_NOT_NULL(list->callback);
    TEST_ASSERT_EQUAL_PTR(&pairs[0], list->callback(list->startIndex));
    TEST_ASSERT_NOT_NULL(list->callback(list->startIndex + 1));
    TEST_ASSERT_EQUAL_STRING("", list->callback(list->startIndex + 1)->item);
    TEST_ASSERT_EQUAL_STRING("", list->callback(list->startIndex + 1)->value);
    TEST_ASSERT_EQUAL_PTR(&pairs[2], list->callback(list->startIndex + 2));
}

void test_review_is_rejected_without_list(void)
{
    nbgl_useCaseReview(TYPE_TRANSACTION, NULL, &C_Warning_64px, "Review", NULL, "Sign", onChoice);
    TEST_ASSERT_EQUAL_INT(1, nb_choices);
    TEST_ASSERT_FALSE(last_choice);
    TEST_ASSERT_NULL(page_callback);
}

void test_review_is_rejected_with_empty_list(void)
{
    // without pairs, the review could not go further than its first page
    nbgl_contentTagValueList_t emptyList = {0};

    for (uint8_t withPairs = 0; withPairs < 2; withPairs++) {
        emptyList.pairs = withPairs ? pairs : NULL;
        nb_choices      = 0;
        page_callback   = NULL;
        nbgl_useCaseReview(
            TYPE_TRANSACTION, &emptyList, &C_Warning_64px, "Review", NULL, "Sign", onChoice);
        TEST_ASSERT_EQUAL_INT(1, nb_choices);
        TEST_ASSERT_FALSE(last_choice);
        TEST_ASSERT_NULL(page_callback);
    }
}

void test_generic_review_is_rejected_with_empty_list(void)
{
    // an intro, an empty tag/value content and an approval page: the empty content would block
    // the review on its intro
    nbgl_content_t         emptyContents[3] = {0};
    nbgl_genericContents_t emptyGeneric     = {0};

    emptyContents[0].type                                = CENTERED_INFO;
    emptyContents[0].content.centeredInfo.text1          = "Intro";
    emptyContents[2].type                                = INFO_LONG_PRESS;
    emptyContents[2].content.infoLongPress.text          = "Sign";
    emptyContents[2].content.infoLongPress.longPressText = "Hold to sign";
    emptyGeneric.contentsList                            = emptyContents;
    emptyGeneric.nbContents                              = 3;

    for (uint8_t confirm = 0; confirm < 2; confirm++) {
        for (uint8_t withPairs = 0; withPairs < 2; withPairs++) {
            memset(&emptyContents[1], 0, sizeof(emptyContents[1]));
            emptyContents[1].type = confirm ? TAG_VALUE_CONFIRM : TAG_VALUE_LIST;
            if (confirm) {
                emptyContents[1].content.tagValueConfirm.tagValueList.pairs
                    = withPairs ? pairs : NULL;
                emptyContents[1].content.tagValueConfirm.confirmationText = "Confirm";
            }
            else {
                emptyContents[1].content.tagValueList.pairs = withPairs ? pairs : NULL;
            }
            nb_rejects    = 0;
            page_callback = NULL;
            nbgl_useCaseGenericReview(&emptyGeneric, "Reject", onReject);
            TEST_ASSERT_EQUAL_INT(1, nb_rejects);
            TEST_ASSERT_NULL(page_callback);
        }
    }
}

void test_streaming_review_is_rejected_without_list(void)
{
    nbgl_useCaseReviewStreamingContinue(NULL, onChoice);
    TEST_ASSERT_EQUAL_INT(1, nb_choices);
    TEST_ASSERT_FALSE(last_choice);
    TEST_ASSERT_NULL(page_callback);
}

void test_alias_without_extension_shows_nothing(void)
{
    checkAliasWithoutExtension(false);
}

void test_alias_without_extension_shows_nothing_with_callback(void)
{
    checkAliasWithoutExtension(true);
}

void test_review_spans_at_least_three_pages(void)
{
    buildList(NB_PAIRS / 3, false);
    nbgl_useCaseGenericReview(&contents, "Reject", onReject);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT8(3, page_nav.nbPages);
}

// ============================================================================
// nbgl_useCaseAddressReview: first page + address page with QR code button
// ============================================================================

// Starts an address review with the given additional list, and checks that it is displayed and
// that the address page, reached from the first page, has the QR code button
static void checkAddressReviewWithQrCode(const nbgl_contentTagValueList_t *additionalList)
{
    nbgl_useCaseAddressReview(
        "0xADDRESS", additionalList, &C_Warning_64px, "Verify address", NULL, onChoice);
    TEST_ASSERT_EQUAL_INT(0, nb_choices);
    TEST_ASSERT_NOT_NULL(page_callback);
    TEST_ASSERT_EQUAL(EXTENDED_CENTER, page_content.type);

    page_callback(page_nav.navWithButtons.navToken, 1);
    TEST_ASSERT_EQUAL(TAG_VALUE_CONFIRM, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(1, page_content.tagValueConfirm.tagValueList.nbPairs);
    TEST_ASSERT_EQUAL_STRING("0xADDRESS", page_content.tagValueConfirm.tagValueList.pairs[0].value);
    TEST_ASSERT_EQUAL_PTR(&QRCODE_ICON, page_content.tagValueConfirm.detailsButtonIcon);
    TEST_ASSERT_EQUAL_INT(0, nb_choices);
}

void test_address_review_with_empty_list_is_displayed(void)
{
    // a zeroed list (no pairs, no callback), as given by the Rust SDK without extra fields
    nbgl_contentTagValueList_t emptyList = {0};

    checkAddressReviewWithQrCode(&emptyList);
}

void test_address_review_without_list_is_displayed(void)
{
    checkAddressReviewWithQrCode(NULL);
}

void test_address_review_is_rejected_without_callback(void)
{
    buildList(NB_PAIRS, true);
    content.content.tagValueConfirm.tagValueList.callback = NULL;
    nbgl_useCaseAddressReview("0xADDRESS",
                              &content.content.tagValueConfirm.tagValueList,
                              &C_Warning_64px,
                              "Verify address",
                              NULL,
                              onChoice);
    TEST_ASSERT_EQUAL_INT(1, nb_choices);
    TEST_ASSERT_FALSE(last_choice);
    TEST_ASSERT_NULL(page_callback);
}

// The QR icon sits next to "Confirm", in the same footer row: extra pairs that fit with the
// confirmation alone stay next to the address
void test_address_review_keeps_fitting_extras_next_to_the_address(void)
{
    nbgl_contentTagValue_t extras[] = {
        {.item = "Signers",   .value = TALLER_IN_LARGE},
        {.item = "Threshold", .value = "2 of 3"       }
    };
    nbgl_contentTagValueList_t list = {.pairs = extras, .nbPairs = 2};

    nbgl_useCaseAddressReview(
        "0xADDRESS", &list, &C_Warning_64px, "Verify address", NULL, onChoice);
    page_callback(page_nav.navWithButtons.navToken, 1);
    TEST_ASSERT_EQUAL(TAG_VALUE_CONFIRM, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(3, page_content.tagValueConfirm.tagValueList.nbPairs);
    TEST_ASSERT_EQUAL_PTR(&QRCODE_ICON, page_content.tagValueConfirm.detailsButtonIcon);
    TEST_ASSERT_NULL(page_content.tagValueConfirm.detailsButtonText);
    TEST_ASSERT_EQUAL_STRING("Confirm", page_content.tagValueConfirm.confirmationText);
}

// ============================================================================
// V-284: an address too long to be fully displayed must be rejected
// ============================================================================

#define ADDR_MAX_NB_PAGES 3

void test_address_review_at_max_length_is_fully_displayed(void)
{
    nb_text_pages = ADDR_MAX_NB_PAGES;
    nbgl_useCaseAddressReview("0xADDRESS", NULL, &C_Warning_64px, "Verify address", NULL, onChoice);
    TEST_ASSERT_EQUAL_INT(0, nb_choices);
    TEST_ASSERT_NOT_NULL(page_callback);
    TEST_ASSERT_EQUAL(EXTENDED_CENTER, page_content.type);
    // first page + one page per address chunk
    TEST_ASSERT_EQUAL_UINT8(1 + ADDR_MAX_NB_PAGES, page_nav.nbPages);

    // every chunk page is displayed, without hiding the end of the address, and the confirmation
    // is only available on the last chunk page
    for (uint8_t page = 1; page <= ADDR_MAX_NB_PAGES; page++) {
        const nbgl_contentTagValueList_t *list;

        page_callback(page_nav.navWithButtons.navToken, page);
        if (page < ADDR_MAX_NB_PAGES) {
            TEST_ASSERT_EQUAL(TAG_VALUE_LIST, page_content.type);
            list = &page_content.tagValueList;
        }
        else {
            TEST_ASSERT_EQUAL(TAG_VALUE_CONFIRM, page_content.type);
            TEST_ASSERT_EQUAL_STRING("Confirm", page_content.tagValueConfirm.confirmationText);
            list = &page_content.tagValueConfirm.tagValueList;
        }
        TEST_ASSERT_EQUAL_UINT8(1, list->nbPairs);
        TEST_ASSERT_EQUAL_STRING("Address", list->pairs[0].item);
        TEST_ASSERT_FALSE(list->hideEndOfLastLine);
    }
    TEST_ASSERT_EQUAL_INT(0, nb_choices);
}

// Checks that an address needing the given number of pages is rejected by both address APIs,
// without displaying anything
static void checkAddressIsRejected(uint8_t nbPages)
{
    nb_text_pages = nbPages;
    nbgl_useCaseAddressReview("0xADDRESS", NULL, &C_Warning_64px, "Verify address", NULL, onChoice);
    TEST_ASSERT_EQUAL_INT(1, nb_choices);
    TEST_ASSERT_FALSE(last_choice);
    TEST_ASSERT_NULL(page_callback);

    nbgl_useCaseAddressConfirmationExt("0xADDRESS", onChoice, NULL);
    TEST_ASSERT_EQUAL_INT(2, nb_choices);
    TEST_ASSERT_FALSE(last_choice);
    TEST_ASSERT_NULL(page_callback);
}

void test_address_review_over_max_length_is_rejected(void)
{
    checkAddressIsRejected(ADDR_MAX_NB_PAGES + 1);
}

void test_address_review_with_overflowed_nb_pages_is_rejected(void)
{
    checkAddressIsRejected(0);
}

void test_address_review_without_address_is_rejected(void)
{
    nbgl_useCaseAddressReview(NULL, NULL, &C_Warning_64px, "Verify address", NULL, onChoice);
    TEST_ASSERT_EQUAL_INT(1, nb_choices);
    TEST_ASSERT_FALSE(last_choice);
    TEST_ASSERT_NULL(page_callback);
}

// ============================================================================
// V-293: custom warning only made of the info field
// ============================================================================

static const nbgl_contentCenter_t customWarningInfo
    = {.title = "Custom warning", .description = "Dangerous operation"};

// Starts an advanced review (regular or streaming) with the given warning
static void startAdvancedReview(const nbgl_warning_t *warning, bool streaming)
{
    if (streaming) {
        nbgl_useCaseAdvancedReviewStreamingStart(
            TYPE_TRANSACTION, &C_Warning_64px, "Review", NULL, warning, onChoice);
    }
    else {
        buildList(NB_PAIRS, false);
        nbgl_useCaseAdvancedReview(TYPE_TRANSACTION,
                                   &content.content.tagValueConfirm.tagValueList,
                                   &C_Warning_64px,
                                   "Review",
                                   NULL,
                                   "Sign",
                                   NULL,
                                   warning,
                                   onChoice);
    }
}

// Checks that the custom warning page is displayed instead of the review, then accepts or rejects
// it, depending on accept
static void checkInfoOnlyWarning(bool streaming, bool accept)
{
    nbgl_warning_t warning = {0};

    warning.info = &customWarningInfo;
    startAdvancedReview(&warning, streaming);

    // the custom warning page shall be drawn, and the review not started
    TEST_ASSERT_EQUAL_PTR(&customWarningInfo, warning_center);
    TEST_ASSERT_TRUE(warning_choice_drawn);
    TEST_ASSERT_NOT_NULL(layout_callback);
    TEST_ASSERT_NULL(page_callback);
    TEST_ASSERT_EQUAL_INT(0, nb_choices);

    if (accept) {
        // bottom button: the review shall start
        layout_callback(warning_choice_token, 1);
        TEST_ASSERT_NOT_NULL(page_callback);
        TEST_ASSERT_EQUAL_INT(0, nb_choices);
    }
    else {
        // top button: the review shall be rejected without being started
        layout_callback(warning_choice_token, 0);
        TEST_ASSERT_NULL(page_callback);
        TEST_ASSERT_EQUAL_INT(1, nb_choices);
        TEST_ASSERT_FALSE(last_choice);
    }
}

void test_info_only_warning_is_displayed_before_review(void)
{
    checkInfoOnlyWarning(false, true);
}

void test_info_only_warning_can_be_rejected(void)
{
    checkInfoOnlyWarning(false, false);
}

void test_info_only_warning_is_displayed_before_streaming_review(void)
{
    checkInfoOnlyWarning(true, true);
}

void test_info_only_warning_can_be_rejected_in_streaming_review(void)
{
    checkInfoOnlyWarning(true, false);
}

// Without any warning (NULL or empty), the review shall start directly
void test_empty_warning_starts_review_directly(void)
{
    nbgl_warning_t warning = {0};

    for (uint8_t streaming = 0; streaming < 2; streaming++) {
        page_callback = NULL;
        startAdvancedReview(NULL, streaming);
        TEST_ASSERT_NOT_NULL(page_callback);
        TEST_ASSERT_FALSE(warning_choice_drawn);

        page_callback = NULL;
        startAdvancedReview(&warning, streaming);
        TEST_ASSERT_NOT_NULL(page_callback);
        TEST_ASSERT_FALSE(warning_choice_drawn);
    }
}

// ============================================================================
// V-295: custom review details accessible from first/last pages of review
// ============================================================================

static const nbgl_warningDetails_t customIntroDetails = {
    .title        = "Intro details",
    .type         = CENTERED_INFO_WARNING,
    .centeredInfo = {.title = "Intro", .description = "Intro details"}
};
static const nbgl_warningDetails_t customReviewDetails = {
    .title        = "Review details",
    .type         = CENTERED_INFO_WARNING,
    .centeredInfo = {.title = "Review", .description = "Review details"}
};

// Checks that the current page has a top-right button with the given icon, and that touching it
// displays either the custom review details or the predefined security report
static void checkTopRightButton(const nbgl_icon_details_t *expectedIcon,
                                bool                       customDetails,
                                const char                *msg)
{
    TEST_ASSERT_EQUAL_PTR_MESSAGE(expectedIcon, page_content.topRightIcon, msg);
    warning_center    = NULL;
    modal_header_text = NULL;
    nb_bars           = 0;
    page_callback(page_content.topRightToken, 0);
    if (customDetails) {
        TEST_ASSERT_EQUAL_PTR_MESSAGE(&customReviewDetails.centeredInfo, warning_center, msg);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(customReviewDetails.title, modal_header_text, msg);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(0, nb_bars, msg);
    }
    else {
        TEST_ASSERT_NULL_MESSAGE(warning_center, msg);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("Security report", modal_header_text, msg);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(1, nb_bars, msg);
    }
}

// Goes through the review (regular or streaming), checking that the top-right button is
// displayed with the given icon in the first and last pages, and only in them
static void checkTopRightButtons(const nbgl_icon_details_t *expectedIcon,
                                 bool                       customDetails,
                                 bool                       streaming)
{
    const char *msg = streaming ? "streaming" : "regular";

    // first page of review
    TEST_ASSERT_NOT_NULL_MESSAGE(page_callback, msg);
    TEST_ASSERT_EQUAL_MESSAGE(EXTENDED_CENTER, page_content.type, msg);
    checkTopRightButton(expectedIcon, customDetails, msg);

    if (streaming) {
        buildList(NB_PAIRS, false);
        nbgl_useCaseReviewStreamingContinue(&content.content.tagValueConfirm.tagValueList,
                                            onChoice);
        TEST_ASSERT_NULL_MESSAGE(page_content.topRightIcon, msg);
        nbgl_useCaseReviewStreamingFinish("Sign", onChoice);
    }
    else {
        uint8_t pageIdx = 0;
        while (page_content.type != INFO_LONG_PRESS) {
            pageIdx++;
            TEST_ASSERT_LESS_THAN_UINT8_MESSAGE(page_nav.nbPages, pageIdx, msg);
            page_callback(page_nav.navWithButtons.navToken, pageIdx);
            if (page_content.type != INFO_LONG_PRESS) {
                // no button in intermediate pages
                TEST_ASSERT_NULL_MESSAGE(page_content.topRightIcon, msg);
            }
        }
    }
    // last page of review
    TEST_ASSERT_EQUAL_MESSAGE(INFO_LONG_PRESS, page_content.type, msg);
    checkTopRightButton(expectedIcon, customDetails, msg);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, nb_choices, msg);
}

// Goes through the review (regular or streaming), checking that the custom review details are
// accessible from the first and last pages, and only from them
static void checkReviewDetails(const nbgl_warning_t *warning, bool streaming)
{
    checkTopRightButtons(
        (warning->reviewTopRightIcon != NULL) ? warning->reviewTopRightIcon : &WARNING_ICON,
        true,
        streaming);
}

// A warning only made of review details (and icon) shall not lead to an ordinary review
void test_review_details_only_warning_is_accessible(void)
{
    nbgl_warning_t warning = {0};

    warning.reviewDetails      = &customReviewDetails;
    warning.reviewTopRightIcon = &C_QRCode_40px;
    for (uint8_t streaming = 0; streaming < 2; streaming++) {
        page_callback = NULL;
        startAdvancedReview(&warning, streaming);
        checkReviewDetails(&warning, streaming);
    }
}

// Without reviewTopRightIcon, a default warning icon shall be used
void test_review_details_without_icon_uses_warning_icon(void)
{
    nbgl_warning_t warning = {0};

    warning.reviewDetails = &customReviewDetails;
    for (uint8_t streaming = 0; streaming < 2; streaming++) {
        page_callback = NULL;
        startAdvancedReview(&warning, streaming);
        checkReviewDetails(&warning, streaming);
    }
}

// With an initial custom warning, the intro details shall not be displayed once the review has
// started, but the review details
void test_review_details_after_initial_warning(void)
{
    nbgl_warning_t warning = {0};

    warning.info               = &customWarningInfo;
    warning.introDetails       = &customIntroDetails;
    warning.reviewDetails      = &customReviewDetails;
    warning.reviewTopRightIcon = &C_QRCode_40px;
    for (uint8_t streaming = 0; streaming < 2; streaming++) {
        page_callback = NULL;
        startAdvancedReview(&warning, streaming);
        // accept the initial warning to start the review
        TEST_ASSERT_TRUE(warning_choice_drawn);
        TEST_ASSERT_NULL(page_callback);
        layout_callback(warning_choice_token, 1);
        checkReviewDetails(&warning, streaming);
    }
}

// Without any warning, no top-right button shall be displayed in first page of review
void test_no_warning_no_review_details_button(void)
{
    for (uint8_t streaming = 0; streaming < 2; streaming++) {
        page_callback = NULL;
        startAdvancedReview(NULL, streaming);
        TEST_ASSERT_NOT_NULL(page_callback);
        TEST_ASSERT_NULL(page_content.topRightIcon);
    }
}

// Starts an advanced review with the given predefined set, with or without the custom fields, and
// checks that the predefined warning is used everywhere, the custom fields being ignored
static void checkPredefinedWarning(uint32_t                   predefinedSet,
                                   const nbgl_icon_details_t *expectedIcon,
                                   bool                       withCustom,
                                   bool                       streaming)
{
    nbgl_warning_t warning = {0};

    warning.predefinedSet = predefinedSet;
    if (withCustom) {
        warning.introDetails       = &customIntroDetails;
        warning.reviewDetails      = &customReviewDetails;
        warning.introTopRightIcon  = &C_Search_40px;
        warning.reviewTopRightIcon = &C_QRCode_40px;
    }
    page_callback         = NULL;
    layout_top_right_icon = NULL;
    warning_choice_drawn  = false;
    startAdvancedReview(&warning, streaming);
    if (HAS_INITIAL_WARNING((&warning))) {
        // the predefined initial warning page shall be drawn, without the custom icon
        TEST_ASSERT_TRUE(warning_choice_drawn);
        TEST_ASSERT_NULL(page_callback);
        TEST_ASSERT_NOT_NULL(layout_top_right_icon);
        TEST_ASSERT_TRUE(layout_top_right_icon != &C_Search_40px);
        TEST_ASSERT_TRUE(warning_center != &customWarningInfo);
        // accept it to start the review
        layout_callback(warning_choice_token, 1);
    }
    else {
        TEST_ASSERT_FALSE(warning_choice_drawn);
    }
    checkTopRightButtons(expectedIcon, false, streaming);
}

// A predefined warning alone shall display the predefined security report
void test_predefined_warning_without_custom_fields(void)
{
    for (uint8_t streaming = 0; streaming < 2; streaming++) {
        checkPredefinedWarning(1 << BLIND_SIGNING_WARN, &WARNING_ICON, false, streaming);
        checkPredefinedWarning(1 << W3C_NO_THREAT_WARN, &PRIVACY_ICON, false, streaming);
    }
}

// With both a threat and a risk, the initial warning shall be the threat one
void test_threat_takes_precedence_over_risk(void)
{
    nbgl_warning_t warning = {0};

    warning.predefinedSet  = (1 << W3C_RISK_DETECTED_WARN) | (1 << W3C_THREAT_DETECTED_WARN);
    warning.reportProvider = "Provider";
    warning.reportUrl      = "ledger.com/report";
    for (uint8_t streaming = 0; streaming < 2; streaming++) {
        const char *msg = streaming ? "streaming" : "regular";

        page_callback        = NULL;
        warning_choice_drawn = false;
        warning_title        = NULL;
        warning_accept_text  = NULL;
        startAdvancedReview(&warning, streaming);
        TEST_ASSERT_TRUE_MESSAGE(warning_choice_drawn, msg);
        TEST_ASSERT_NULL_MESSAGE(page_callback, msg);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("Critical threat", warning_title, msg);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("Accept threat and continue", warning_accept_text, msg);
    }
}

// The signature confirmation prefix follows the warnings, the threat taking precedence over a risk
void test_sign_prefix(void)
{
    nbgl_warning_t warning = {0};

    TEST_ASSERT_EQUAL_STRING("Sign", nbgl_useCaseGetSignPrefix(NULL));
    TEST_ASSERT_EQUAL_STRING("Sign", nbgl_useCaseGetSignPrefix(&warning));
    warning.predefinedSet = 1 << W3C_NO_THREAT_WARN;
    TEST_ASSERT_EQUAL_STRING("Sign", nbgl_useCaseGetSignPrefix(&warning));
    warning.predefinedSet = 1 << W3C_RISK_DETECTED_WARN;
    TEST_ASSERT_EQUAL_STRING("Accept risk and sign", nbgl_useCaseGetSignPrefix(&warning));
    warning.predefinedSet = 1 << BLIND_SIGNING_WARN;
    TEST_ASSERT_EQUAL_STRING("Accept risk and sign", nbgl_useCaseGetSignPrefix(&warning));
    warning.predefinedSet = 1 << GATED_SIGNING_WARN;
    TEST_ASSERT_EQUAL_STRING("Accept risk and sign", nbgl_useCaseGetSignPrefix(&warning));
    warning.predefinedSet = 1 << W3C_THREAT_DETECTED_WARN;
    TEST_ASSERT_EQUAL_STRING("Accept threat and sign", nbgl_useCaseGetSignPrefix(&warning));
    warning.predefinedSet = (1 << W3C_RISK_DETECTED_WARN) | (1 << W3C_THREAT_DETECTED_WARN)
                            | (1 << BLIND_SIGNING_WARN);
    TEST_ASSERT_EQUAL_STRING("Accept threat and sign", nbgl_useCaseGetSignPrefix(&warning));
}

// When both a predefined warning and custom fields are given, the predefined warning shall take
// precedence: neither the custom icons nor the custom details shall be displayed
void test_predefined_warning_takes_precedence_over_custom_fields(void)
{
    for (uint8_t streaming = 0; streaming < 2; streaming++) {
        checkPredefinedWarning(1 << BLIND_SIGNING_WARN, &WARNING_ICON, true, streaming);
        checkPredefinedWarning(1 << W3C_NO_THREAT_WARN, &PRIVACY_ICON, true, streaming);
    }
}

// ============================================================================
// V-162: a gated signing only warning shall display its initial warning page
// ============================================================================

// A GATED_SIGNING_WARN only warning shall display the gated signing initial page (with explicit
// risk acceptance) before the review, then the same top-right buttons as blind signing
void test_gated_signing_only_warning_is_displayed_before_review(void)
{
    nbgl_warning_t warning = {.predefinedSet = (1 << GATED_SIGNING_WARN)};

    for (uint8_t streaming = 0; streaming < 2; streaming++) {
        page_callback        = NULL;
        warning_choice_drawn = false;
        center_description   = NULL;
        startAdvancedReview(&warning, streaming);

        // the gated signing warning page shall be drawn, and the review not started
        TEST_ASSERT_TRUE(warning_choice_drawn);
        TEST_ASSERT_NULL(page_callback);
        TEST_ASSERT_EQUAL_INT(0, nb_choices);
        TEST_ASSERT_NOT_NULL(center_description);
        TEST_ASSERT_NOT_NULL(strstr(center_description, "ledger.com/integrated-apps"));
        // the caller's warning shall not be modified
        TEST_ASSERT_EQUAL_UINT32(1 << GATED_SIGNING_WARN, warning.predefinedSet);

        // accept the risk: the review shall start, with the blind signing top-right buttons
        layout_callback(warning_choice_token, 1);
        checkTopRightButtons(&WARNING_ICON, false, streaming);
    }
}

// A GATED_SIGNING_WARN only warning page shall allow to reject the operation without reviewing
void test_gated_signing_only_warning_can_be_rejected(void)
{
    nbgl_warning_t warning = {.predefinedSet = (1 << GATED_SIGNING_WARN)};

    for (uint8_t streaming = 0; streaming < 2; streaming++) {
        page_callback        = NULL;
        warning_choice_drawn = false;
        nb_choices           = 0;
        startAdvancedReview(&warning, streaming);
        TEST_ASSERT_TRUE(warning_choice_drawn);

        layout_callback(warning_choice_token, 0);
        TEST_ASSERT_NULL(page_callback);
        TEST_ASSERT_EQUAL_INT(1, nb_choices);
        TEST_ASSERT_FALSE(last_choice);
    }
}

// ============================================================================
// nbMaxLinesForValue of the pairs: a value with a max number of lines is counted with its
// truncated height to split the pages, so it shares its page and never needs a "More" page
// ============================================================================

#define NB_PAIRS_WITH_LONG_VALUE 3

// the max number of lines of a pair is in the bit-field byte of the pair, so the size of the
// public structure is unchanged: 3 pointers + the bit-field byte (padded)
_Static_assert(sizeof(nbgl_contentTagValue_t) == (4 * sizeof(void *)),
               "nbgl_contentTagValue_t size changed");

// Builds a TAG_VALUE_LIST of NB_PAIRS_WITH_LONG_VALUE pairs, the first one with LONG_VALUE
static void buildListWithLongValue(uint8_t pairMaxLines,
                                   uint8_t listMaxLines,
                                   bool    alias,
                                   bool    withCallback)
{
    memset(pairs, 0, NB_PAIRS * sizeof(nbgl_contentTagValue_t));
    for (uint8_t i = 0; i < NB_PAIRS_WITH_LONG_VALUE; i++) {
        pairs[i].item  = items[i];
        pairs[i].value = aliases[i];
    }
    pairs[0].value              = LONG_VALUE;
    pairs[0].nbMaxLinesForValue = pairMaxLines;
    if (alias) {
        pairs[0].aliasValue = 1;
        pairs[0].extension  = &extensions[0];
    }

    memset(&content, 0, sizeof(content));
    content.type                                    = TAG_VALUE_LIST;
    content.content.tagValueList.nbPairs            = NB_PAIRS_WITH_LONG_VALUE;
    content.content.tagValueList.nbMaxLinesForValue = listMaxLines;
    if (withCallback) {
        content.content.tagValueList.callback   = getPair;
        content.content.tagValueList.startIndex = callbackBase;
    }
    else {
        content.content.tagValueList.pairs = pairs;
    }

    contents.callbackCallNeeded = false;
    contents.contentsList       = &content;
    contents.nbContents         = 1;
}

// Returns the number of pages of the given list, split by the public helper used by applications
static uint8_t getNbPagesWithPublicHelper(const nbgl_contentTagValueList_t *tagValueList)
{
    uint8_t nbPages = 0;
    uint8_t i       = 0;
    bool    flag;

    while (i < tagValueList->nbPairs) {
        i += nbgl_useCaseGetNbTagValuesInPage(tagValueList->nbPairs - i, tagValueList, i, &flag);
        nbPages++;
    }
    return nbPages;
}

// Checks that the long value shares its page with the other pairs, without "More" button
static void checkLongValueSharesItsPage(uint8_t pairMaxLines,
                                        uint8_t listMaxLines,
                                        bool    alias,
                                        bool    withCallback)
{
    buildListWithLongValue(pairMaxLines, listMaxLines, alias, withCallback);
    TEST_ASSERT_EQUAL_UINT8(1, getNbPagesWithPublicHelper(&content.content.tagValueList));

    nbgl_useCaseGenericReview(&contents, "Reject", onReject);
    TEST_ASSERT_EQUAL(TAG_VALUE_LIST, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(NB_PAIRS_WITH_LONG_VALUE, page_content.tagValueList.nbPairs);
}

// Checks that the long value is alone in its page, with a "More" button, as without max
static void checkLongValueUsesDetailsPage(uint8_t listMaxLines, bool withCallback)
{
    buildListWithLongValue(0, listMaxLines, false, withCallback);
    TEST_ASSERT_EQUAL_UINT8(2, getNbPagesWithPublicHelper(&content.content.tagValueList));

    nbgl_useCaseGenericReview(&contents, "Reject", onReject);
    TEST_ASSERT_EQUAL(TAG_VALUE_DETAILS, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(1, page_content.tagValueDetails.tagValueList.nbPairs);
    TEST_ASSERT_EQUAL_UINT8(NB_MAX_LINES_IN_REVIEW,
                            page_content.tagValueDetails.tagValueList.nbMaxLinesForValue);
}

void test_pair_max_lines_shares_page(void)
{
    for (uint8_t withCallback = 0; withCallback < 2; withCallback++) {
        for (uint8_t maxLines = 1; maxLines <= 3; maxLines++) {
            checkLongValueSharesItsPage(maxLines, 0, false, withCallback);
            checkLongValueSharesItsPage(maxLines, 0, true, withCallback);
            // the smallest of the list and pair max is used
            checkLongValueSharesItsPage(maxLines, NB_MAX_LINES_IN_REVIEW, false, withCallback);
        }
    }
}

void test_no_pair_max_lines_uses_details_page(void)
{
    for (uint8_t withCallback = 0; withCallback < 2; withCallback++) {
        checkLongValueUsesDetailsPage(0, withCallback);
        // a list max smaller than NB_MAX_LINES_IN_REVIEW is overridden by the review, so it
        // changes nothing
        checkLongValueUsesDetailsPage(2, withCallback);
    }
}

// ============================================================================
// Details of a TAG_VALUE_LIST_ALIAS alias: the pairs of each modal page must fit in the page, with
// the font used to draw them (small bold for values), in which their values take 2 lines
// ============================================================================

#define NB_ALIAS_LIST_PAIRS  8
// max number of pairs of an alias list (nbPairs is an uint8_t)
#define MAX_ALIAS_LIST_PAIRS 255

static nbgl_contentTagValue_t     aliasListPairs[MAX_ALIAS_LIST_PAIRS];
static nbgl_contentTagValueList_t aliasList;

// Builds a list of NB_ALIAS_LIST_PAIRS alias pairs with WIDER_IN_BOLD values, to be changed by
// the caller before calling openAliasListModal()
static void buildAliasList(void)
{
    memset(aliasListPairs, 0, sizeof(aliasListPairs));
    for (uint8_t i = 0; i < NB_ALIAS_LIST_PAIRS; i++) {
        aliasListPairs[i].item       = items[i];
        aliasListPairs[i].value      = WIDER_IN_BOLD;
        aliasListPairs[i].aliasValue = 1;
    }
    memset(&aliasList, 0, sizeof(aliasList));
    aliasList.pairs   = aliasListPairs;
    aliasList.nbPairs = NB_ALIAS_LIST_PAIRS;
}

// Starts a review whose first pair has the alias list as alias, and touches this alias
static void openAliasListModal(void)
{
    buildList(NB_PAIRS, false);
    extensions[0].aliasType    = TAG_VALUE_LIST_ALIAS;
    extensions[0].tagValuelist = &aliasList;
    nbgl_useCaseGenericReview(&contents, "Reject", onReject);
    modal_pages_expected = true;
    touchAlias(0);
    TEST_ASSERT_NOT_NULL(modal_callback);
}

// Checks that the current modal page displays the pairs of the alias list from firstPair, and
// returns its number of pairs
static uint8_t checkAliasListModalPage(uint16_t firstPair, uint16_t pairHeight)
{
    uint8_t nbPairs = modal_content.tagValueList.nbPairs;
    TEST_ASSERT_EQUAL(TAG_VALUE_LIST, modal_content.type);
    TEST_ASSERT_GREATER_THAN_UINT8(0, nbPairs);
    TEST_ASSERT_LESS_OR_EQUAL_UINT16(aliasList.nbPairs, firstPair + nbPairs);
    if (aliasList.pairs != NULL) {
        TEST_ASSERT_EQUAL_PTR(&aliasListPairs[firstPair], modal_content.tagValueList.pairs);
    }
    else {
        const nbgl_contentTagValueList_t *drawn = &modal_content.tagValueList;
        TEST_ASSERT_NULL(drawn->pairs);
        TEST_ASSERT_NOT_NULL(drawn->callback);
        TEST_ASSERT_EQUAL_UINT8(aliasList.startIndex + firstPair, drawn->startIndex);
        for (uint8_t i = 0; i < nbPairs; i++) {
            TEST_ASSERT_EQUAL_PTR(&aliasListPairs[firstPair + i],
                                  drawn->callback(drawn->startIndex + i));
        }
    }
    if (pairHeight > 0) {
        TEST_ASSERT_LESS_THAN_UINT16(
            TAG_VALUE_AREA_HEIGHT,
            PRE_TAG_VALUE_MARGIN + nbPairs * pairHeight + (nbPairs - 1) * INTER_TAG_VALUE_MARGIN);
    }
    return nbPairs;
}

// Goes through all modal pages, checking that each page contains at least one pair and that all
// pairs are displayed once. If pairHeight is not 0, also checks that the pairs fit in each page.
// If the alias list uses a callback, the pairs of each page must be retrieved with the callback of
// the page, from its startIndex. Then goes back from the last page to the first one, checking that
// each page displays the same pairs as in forward direction
static void checkAliasListModalPages(uint16_t pairHeight)
{
    uint16_t firstPairs[MAX_ALIAS_LIST_PAIRS];
    uint16_t nbPairsDrawn = 0;
    uint8_t  nbPages      = modal_nav.nbPages;

    TEST_ASSERT_GREATER_THAN_UINT8(0, nbPages);
    for (uint8_t page = 0; page < nbPages; page++) {
        TEST_ASSERT_EQUAL_UINT8(page, modal_nav.activePage);
        firstPairs[page] = nbPairsDrawn;
        nbPairsDrawn += checkAliasListModalPage(nbPairsDrawn, pairHeight);
        if ((page + 1) < nbPages) {
            modal_callback(modal_nav.navWithButtons.navToken, page + 1);
        }
    }
    TEST_ASSERT_EQUAL_UINT16(aliasList.nbPairs, nbPairsDrawn);
    // backward direction
    for (int16_t page = nbPages - 2; page >= 0; page--) {
        modal_callback(modal_nav.navWithButtons.navToken, page);
        TEST_ASSERT_EQUAL_UINT8(page, modal_nav.activePage);
        checkAliasListModalPage(firstPairs[page], pairHeight);
    }
}

void test_alias_list_modal_pages_fit(void)
{
    buildAliasList();
    openAliasListModal();
    // height of a pair as drawn: tag, space, and value on 2 lines
    checkAliasListModalPages(TEXT_HEIGHT + TAG_VALUE_INTERVALE + 2 * TEXT_HEIGHT);
}

void test_alias_list_modal_pair_filling_page_has_its_page(void)
{
    // a pair too tall to share a modal page with another pair, but fitting alone in it, is
    // displayed alone in its page, in full (not truncated)
    buildAliasList();
    aliasListPairs[0].value = PAGE_VALUE;
    openAliasListModal();
    TEST_ASSERT_EQUAL_UINT8(1, modal_content.tagValueList.nbPairs);
    TEST_ASSERT_EQUAL_UINT8(0, modal_content.tagValueList.nbMaxLinesForValue);
    checkAliasListModalPages(0);
}

// first index given to the callback of the alias list (its startIndex)
#define ALIAS_LIST_START_INDEX 20

static nbgl_contentTagValue_t *getAliasListPair(uint8_t pairIndex)
{
    TEST_ASSERT_GREATER_OR_EQUAL_UINT8(aliasList.startIndex, pairIndex);
    TEST_ASSERT_LESS_THAN_UINT16(aliasList.startIndex + aliasList.nbPairs, pairIndex);
    return &aliasListPairs[pairIndex - aliasList.startIndex];
}

// Changes the alias list built by buildAliasList() to a list using a callback
static void useAliasListCallback(void)
{
    aliasList.pairs      = NULL;
    aliasList.callback   = getAliasListPair;
    aliasList.startIndex = ALIAS_LIST_START_INDEX;
}

void test_alias_list_modal_with_callback(void)
{
    // the pairs of an alias list using a callback are split in pages as the static ones, and each
    // modal page gets them with the callback, from startIndex. The callback of the page gives the
    // pairs of the application as is (same pointers), so their own nbMaxLinesForValue reaches
    // the layout
    buildAliasList();
    useAliasListCallback();
    openAliasListModal();
    TEST_ASSERT_GREATER_THAN_UINT8(1, modal_nav.nbPages);
    // height of a pair as drawn: tag, space, and value on 2 lines
    checkAliasListModalPages(TEXT_HEIGHT + TAG_VALUE_INTERVALE + 2 * TEXT_HEIGHT);
}

void test_alias_list_modal_with_callback_pair_filling_page(void)
{
    // pairs filling a page of an alias list using a callback are alone in their page and not
    // truncated, as the static ones
    buildAliasList();
    aliasListPairs[0].value = PAGE_VALUE;
    aliasListPairs[1].value = PAGE_VALUE;
    useAliasListCallback();
    openAliasListModal();
    TEST_ASSERT_GREATER_THAN_UINT8(2, modal_nav.nbPages);
    for (uint8_t page = 0; page < 2; page++) {
        if (page > 0) {
            modal_callback(modal_nav.navWithButtons.navToken, page);
        }
        TEST_ASSERT_EQUAL_UINT8(1, modal_content.tagValueList.nbPairs);
        TEST_ASSERT_EQUAL_UINT8(0, modal_content.tagValueList.nbMaxLinesForValue);
    }
    // open the modal again to check all pages from the first one: touching the alias calls
    // displayTagValueListModal(), which resets detailsContext
    openAliasListModal();
    checkAliasListModalPages(0);
}

// V-300: the modal pages of an alias list were limited to 32, the pairs beyond were silently never
// displayed. Builds a list of nbPairs pairs, each one too tall to fit with another one, so that
// every pair has its own page (as many pages as pairs), optionally using a callback (with the
// given startIndex), and checks that all pairs are reachable in both directions
static void checkAliasListModalWithManyPages(uint8_t nbPairs, bool withCallback, uint8_t startIndex)
{
    memset(aliasListPairs, 0, sizeof(aliasListPairs));
    for (uint16_t i = 0; i < nbPairs; i++) {
        aliasListPairs[i].item  = "Item";
        aliasListPairs[i].value = PAGE_VALUE;
    }
    memset(&aliasList, 0, sizeof(aliasList));
    aliasList.pairs   = aliasListPairs;
    aliasList.nbPairs = nbPairs;
    if (withCallback) {
        aliasList.pairs      = NULL;
        aliasList.callback   = getAliasListPair;
        aliasList.startIndex = startIndex;
    }
    openAliasListModal();
    TEST_ASSERT_EQUAL_UINT8(nbPairs, modal_nav.nbPages);
    checkAliasListModalPages(0);
}

void test_alias_list_modal_31_32_33_pages(void)
{
    for (uint8_t withCallback = 0; withCallback < 2; withCallback++) {
        checkAliasListModalWithManyPages(31, withCallback, ALIAS_LIST_START_INDEX);
        checkAliasListModalWithManyPages(32, withCallback, ALIAS_LIST_START_INDEX);
        checkAliasListModalWithManyPages(33, withCallback, ALIAS_LIST_START_INDEX);
    }
}

void test_alias_list_modal_max_pages(void)
{
    // a list of 255 pairs, each in its own page: 255 pages, all reachable
    checkAliasListModalWithManyPages(MAX_ALIAS_LIST_PAIRS, false, 0);
    checkAliasListModalWithManyPages(MAX_ALIAS_LIST_PAIRS, true, 0);
}

void test_alias_list_modal_many_pages_of_several_pairs(void)
{
    // a list of 255 short pairs, several per page, needing more than 32 pages: all pairs are
    // reachable in both directions, and fit in their page
    memset(aliasListPairs, 0, sizeof(aliasListPairs));
    for (uint16_t i = 0; i < MAX_ALIAS_LIST_PAIRS; i++) {
        aliasListPairs[i].item  = "Item";
        aliasListPairs[i].value = WIDER_IN_BOLD;
    }
    memset(&aliasList, 0, sizeof(aliasList));
    aliasList.pairs   = aliasListPairs;
    aliasList.nbPairs = MAX_ALIAS_LIST_PAIRS;
    openAliasListModal();
    TEST_ASSERT_GREATER_THAN_UINT8(32, modal_nav.nbPages);
    TEST_ASSERT_LESS_THAN_UINT8(MAX_ALIAS_LIST_PAIRS, modal_nav.nbPages);
    checkAliasListModalPages(TEXT_HEIGHT + TAG_VALUE_INTERVALE + 2 * TEXT_HEIGHT);
}

// ============================================================================
// V-396: a review whose TAG_VALUE_LIST_ALIAS details can't be displayed in full (no list, empty
// list, or list using a callback not providing all its pairs) must be rejected when started,
// instead of displaying empty details when touching the alias
// ============================================================================

static nbgl_contentTagValue_t *getAliasListPairWithMissing(uint8_t pairIndex)
{
    if (pairIndex == aliasList.startIndex + 2) {
        return NULL;
    }
    return getAliasListPair(pairIndex);
}

// Starts a generic review, then a simple review, whose first pair has the alias list as alias
// (the review list itself using a callback or not), and checks that both are rejected
static void checkReviewWithAliasListIsRejected(bool withCallback)
{
    buildList(NB_PAIRS, withCallback);
    extensions[0].aliasType    = TAG_VALUE_LIST_ALIAS;
    extensions[0].tagValuelist = &aliasList;
    nbgl_useCaseGenericReview(&contents, "Reject", onReject);
    TEST_ASSERT_EQUAL_INT(1, nb_rejects);
    TEST_ASSERT_NULL(page_callback);

    nbgl_useCaseReview(TYPE_TRANSACTION,
                       &content.content.tagValueConfirm.tagValueList,
                       &C_Warning_64px,
                       "Review",
                       NULL,
                       "Sign",
                       onChoice);
    TEST_ASSERT_EQUAL_INT(1, nb_choices);
    TEST_ASSERT_FALSE(last_choice);
    TEST_ASSERT_NULL(page_callback);
    nb_rejects = 0;
    nb_choices = 0;
}

void test_review_is_rejected_on_missing_alias_list_callback_pair(void)
{
    for (uint8_t withCallback = 0; withCallback < 2; withCallback++) {
        buildAliasList();
        useAliasListCallback();
        aliasList.callback = getAliasListPairWithMissing;
        checkReviewWithAliasListIsRejected(withCallback);
    }
}

void test_review_is_rejected_without_alias_list_callback(void)
{
    for (uint8_t withCallback = 0; withCallback < 2; withCallback++) {
        buildAliasList();
        useAliasListCallback();
        aliasList.callback = NULL;
        checkReviewWithAliasListIsRejected(withCallback);
    }
}

void test_review_is_rejected_on_alias_list_callback_index_overflow(void)
{
    for (uint8_t withCallback = 0; withCallback < 2; withCallback++) {
        buildAliasList();
        useAliasListCallback();
        // the last pair would be retrieved with callback(UINT8_MAX + 1), wrapping to 0
        aliasList.startIndex = UINT8_MAX + 2 - NB_ALIAS_LIST_PAIRS;
        checkReviewWithAliasListIsRejected(withCallback);
    }
}

void test_review_is_rejected_without_alias_list(void)
{
    for (uint8_t withCallback = 0; withCallback < 2; withCallback++) {
        buildList(NB_PAIRS, withCallback);
        extensions[0].aliasType    = TAG_VALUE_LIST_ALIAS;
        extensions[0].tagValuelist = NULL;
        nbgl_useCaseGenericReview(&contents, "Reject", onReject);
        TEST_ASSERT_EQUAL_INT(1, nb_rejects);
        TEST_ASSERT_NULL(page_callback);
        nb_rejects = 0;
    }
}

void test_review_is_rejected_with_empty_alias_list(void)
{
    for (uint8_t withCallback = 0; withCallback < 2; withCallback++) {
        buildAliasList();
        aliasList.nbPairs = 0;
        checkReviewWithAliasListIsRejected(withCallback);
    }
}

// V-407: a pair of an alias list too tall to fit in a page of the modal would be truncated, the
// end of its value never being displayed, so the review must be rejected, whatever the position of
// the pair in the list, and whether the alias list (and the review list) uses a callback or not
static void checkReviewWithTooLongAliasPairIsRejected(const char *value, uint8_t pairIndex)
{
    for (uint8_t aliasWithCallback = 0; aliasWithCallback < 2; aliasWithCallback++) {
        for (uint8_t withCallback = 0; withCallback < 2; withCallback++) {
            buildAliasList();
            aliasListPairs[pairIndex].value = value;
            if (aliasWithCallback) {
                useAliasListCallback();
            }
            checkReviewWithAliasListIsRejected(withCallback);
        }
    }
}

void test_review_is_rejected_with_too_long_alias_pair(void)
{
    checkReviewWithTooLongAliasPairIsRejected(LONG_VALUE, 0);
    checkReviewWithTooLongAliasPairIsRejected(LONG_VALUE, NB_ALIAS_LIST_PAIRS - 1);
    // one line too many is enough to be rejected
    checkReviewWithTooLongAliasPairIsRejected(PAGE_VALUE_PLUS_ONE, 0);
    checkReviewWithTooLongAliasPairIsRejected(PAGE_VALUE_PLUS_ONE, NB_ALIAS_LIST_PAIRS - 1);
}

void test_review_is_rejected_with_too_long_alias_pair_tag(void)
{
    // a tag too tall to fit in a page can't be displayed in full either
    for (uint8_t aliasWithCallback = 0; aliasWithCallback < 2; aliasWithCallback++) {
        buildAliasList();
        aliasListPairs[1].item = TALL_TEXT;
        if (aliasWithCallback) {
            useAliasListCallback();
        }
        checkReviewWithAliasListIsRejected(false);
    }
}

void test_review_with_alias_pair_limited_by_application_is_accepted(void)
{
    // a max number of lines explicitly set by the application on a pair of the alias list is
    // honored: the pair fits in the page with this number of lines, so the review is accepted
    buildAliasList();
    aliasListPairs[0].value              = LONG_VALUE;
    aliasListPairs[0].nbMaxLinesForValue = 3;
    openAliasListModal();
    TEST_ASSERT_EQUAL_INT(0, nb_rejects);
    checkAliasListModalPages(0);
}

// An INFO_LIST_ALIAS alias without info list, or with an empty one, must be rejected too
// (touching it used to dereference the NULL list, or to display an empty modal)
static void checkReviewWithAliasInfoListIsRejected(const nbgl_contentInfoList_t *infoList)
{
    for (uint8_t withCallback = 0; withCallback < 2; withCallback++) {
        buildList(NB_PAIRS, withCallback);
        extensions[0].aliasType = INFO_LIST_ALIAS;
        extensions[0].infolist  = infoList;
        nbgl_useCaseGenericReview(&contents, "Reject", onReject);
        TEST_ASSERT_EQUAL_INT(1, nb_rejects);
        TEST_ASSERT_NULL(page_callback);

        nbgl_useCaseReview(TYPE_TRANSACTION,
                           &content.content.tagValueConfirm.tagValueList,
                           &C_Warning_64px,
                           "Review",
                           NULL,
                           "Sign",
                           onChoice);
        TEST_ASSERT_EQUAL_INT(1, nb_choices);
        TEST_ASSERT_FALSE(last_choice);
        TEST_ASSERT_NULL(page_callback);
        nb_rejects = 0;
        nb_choices = 0;
    }
}

void test_review_is_rejected_without_alias_info_list(void)
{
    checkReviewWithAliasInfoListIsRejected(NULL);
}

void test_review_is_rejected_with_empty_alias_info_list(void)
{
    static const char *const      infoTypes[]    = {"type"};
    static const char *const      infoContents[] = {"content"};
    static nbgl_contentInfoList_t infoList;

    memset(&infoList, 0, sizeof(infoList));
    infoList.infoTypes    = infoTypes;
    infoList.infoContents = infoContents;
    infoList.nbInfos      = 0;
    checkReviewWithAliasInfoListIsRejected(&infoList);
}

void test_review_with_alias_list_at_uint8_limit_is_accepted(void)
{
    // the last pair of the alias list is retrieved with callback(UINT8_MAX)
    buildAliasList();
    useAliasListCallback();
    aliasList.startIndex = UINT8_MAX + 1 - NB_ALIAS_LIST_PAIRS;
    openAliasListModal();
    TEST_ASSERT_EQUAL_INT(0, nb_rejects);
    checkAliasListModalPages(0);
}

// ============================================================================
// Review pages are split with the font used to draw their values
// ============================================================================

// Builds a list of NB_PAIRS pairs with the given value, and smallCaseForValue set to true
static void buildSmallCaseList(nbgl_contentType_t type, const char *value)
{
    nbgl_contentTagValueList_t *list;

    memset(pairs, 0, NB_PAIRS * sizeof(nbgl_contentTagValue_t));
    for (uint8_t i = 0; i < NB_PAIRS; i++) {
        pairs[i].item  = items[i];
        pairs[i].value = value;
    }
    memset(&content, 0, sizeof(content));
    content.type = type;
    if (type == TAG_VALUE_CONFIRM) {
        list = &content.content.tagValueConfirm.tagValueList;
        content.content.tagValueConfirm.confirmationText  = "Confirm";
        content.content.tagValueConfirm.confirmationToken = CONFIRMATION_TOKEN;
    }
    else {
        list = &content.content.tagValueList;
    }
    list->pairs             = pairs;
    list->nbPairs           = NB_PAIRS;
    list->smallCaseForValue = true;

    contents.callbackCallNeeded = false;
    contents.contentsList       = &content;
    contents.nbContents         = 1;
}

// Goes through the pages of the review, checking that they are drawn with the given
// smallCaseForValue, that pairs of the given height fit in each page, and that all pairs are
// displayed
static void checkReviewPagesFit(bool smallCaseDrawn, uint16_t pairHeight)
{
    uint8_t nbPairsDrawn = 0;

    nbgl_useCaseGenericReview(&contents, "Reject", onReject);
    for (uint8_t page = 0; nbPairsDrawn < NB_PAIRS; page++) {
        const nbgl_contentTagValueList_t *list;
        TEST_ASSERT_LESS_THAN_UINT8(page_nav.nbPages, page);
        if (page > 0) {
            page_callback(page_nav.navWithButtons.navToken, page);
        }
        list = (page_content.type == TAG_VALUE_CONFIRM) ? &page_content.tagValueConfirm.tagValueList
                                                        : &page_content.tagValueList;
        TEST_ASSERT_EQUAL(smallCaseDrawn, list->smallCaseForValue);
        TEST_ASSERT_GREATER_THAN_UINT8(0, list->nbPairs);
        TEST_ASSERT_LESS_THAN_UINT16(TAG_VALUE_AREA_HEIGHT,
                                     PRE_TAG_VALUE_MARGIN + list->nbPairs * pairHeight
                                         + (list->nbPairs - 1) * INTER_TAG_VALUE_MARGIN);
        nbPairsDrawn += list->nbPairs;
    }
    TEST_ASSERT_EQUAL_UINT8(NB_PAIRS, nbPairsDrawn);
}

void test_review_list_pages_split_with_drawn_font(void)
{
    // a TAG_VALUE_LIST is drawn with the large font, whatever smallCaseForValue
    buildSmallCaseList(TAG_VALUE_LIST, TALLER_IN_LARGE);
    checkReviewPagesFit(false, TEXT_HEIGHT + TAG_VALUE_INTERVALE + 3 * TEXT_HEIGHT);
}

void test_review_confirm_pages_split_with_drawn_font(void)
{
    // a TAG_VALUE_CONFIRM is drawn with its smallCaseForValue, so with the small bold font
    buildSmallCaseList(TAG_VALUE_CONFIRM, WIDER_IN_BOLD);
    checkReviewPagesFit(true, TEXT_HEIGHT + TAG_VALUE_INTERVALE + 2 * TEXT_HEIGHT);
}

// ============================================================================
// "More" details modal: its pages are counted with the font used to display them, so the last page
// displays the end of the value, and going back displays the same pages as going forward
// ============================================================================

// Starts a generic review of a single pair with MORE_VALUE as value, too long for a review page: it
// has a "More" button
static void startMoreValueReview(void)
{
    memset(pairs, 0, NB_PAIRS * sizeof(nbgl_contentTagValue_t));
    pairs[0].item  = items[0];
    pairs[0].value = MORE_VALUE;
    memset(&content, 0, sizeof(content));
    content.type                         = TAG_VALUE_LIST;
    content.content.tagValueList.pairs   = pairs;
    content.content.tagValueList.nbPairs = 1;
    contents.callbackCallNeeded          = false;
    contents.contentsList                = &content;
    contents.nbContents                  = 1;
    nbgl_useCaseGenericReview(&contents, "Reject", onReject);
}

// Opens the "More" details modal of the review started with startMoreValueReview(), and checks that
// all its pages are reachable, the last one displaying the end of the value, and that going back
// displays the same pages as going forward. Returns the number of pages of the modal
static uint8_t checkMoreDetailsPages(void)
{
    static const char *pagesStart[UINT8_MAX];
    uint8_t            nbPages;

    TEST_ASSERT_EQUAL(TAG_VALUE_DETAILS, page_content.type);

    modal_pages_expected = true;
    page_callback(page_content.tagValueDetails.detailsButtonToken, 0);
    TEST_ASSERT_NOT_NULL(modal_callback);
    nbPages = modal_nav.nbPages;
    TEST_ASSERT_GREATER_THAN_UINT8(1, nbPages);

    // forward: every page but the last one is cut, the last one displays the end of the value
    for (uint8_t page = 0; page < nbPages; page++) {
        if (page > 0) {
            modal_callback(modal_nav.navWithButtons.navToken, page);
        }
        pagesStart[page] = modal_content.tagValueList.pairs[0].value;
        TEST_ASSERT_TRUE(isInMoreValue(pagesStart[page]));
        if (page < (nbPages - 1)) {
            TEST_ASSERT_EQUAL_UINT8(NB_MAX_LINES_IN_DETAILS,
                                    modal_content.tagValueList.nbMaxLinesForValue);
        }
        else {
            TEST_ASSERT_EQUAL_UINT8(0, modal_content.tagValueList.nbMaxLinesForValue);
            TEST_ASSERT_LESS_OR_EQUAL_UINT16(
                NB_MAX_LINES_IN_DETAILS * getNbCharsPerLine(SMALL_BOLD_FONT),
                strlen(pagesStart[page]));
        }
    }
    // the last page displays the end of the value
    TEST_ASSERT_EQUAL_PTR(&MORE_VALUE[strlen(MORE_VALUE)],
                          pagesStart[nbPages - 1] + strlen(pagesStart[nbPages - 1]));
    // backward: the same pages
    for (int page = nbPages - 2; page >= 0; page--) {
        modal_callback(modal_nav.navWithButtons.navToken, page);
        TEST_ASSERT_EQUAL_PTR(pagesStart[page], modal_content.tagValueList.pairs[0].value);
    }
    return nbPages;
}

void test_more_details_pages_show_whole_value(void)
{
    setMoreValue(MORE_VALUE_LEN);
    startMoreValueReview();
    checkMoreDetailsPages();
}

// V-408: the "More" details modal has at most UINT8_MAX pages. A value needing exactly this number
// of pages is displayed in full
void test_more_details_with_max_pages_shows_whole_value(void)
{
    setMoreValue(MAX_DETAILS_VALUE_LEN);
    startMoreValueReview();
    TEST_ASSERT_EQUAL_INT(0, nb_rejects);
    TEST_ASSERT_EQUAL_UINT8(UINT8_MAX, checkMoreDetailsPages());
}

// V-408: a value needing more pages than UINT8_MAX in the "More" details modal used to be silently
// cut after the last page, its end being never displayed before approving. Such a review must be
// rejected when started (fail closed), whether the list uses a callback or not, whatever the
// position of the pair in the list
static void checkReviewWithTooLongDetailsIsRejected(uint16_t len, uint8_t pairIndex)
{
    setMoreValue(len);
    for (uint8_t withCallback = 0; withCallback < 2; withCallback++) {
        buildList(NB_PAIRS, withCallback);
        pairs[pairIndex].value      = MORE_VALUE;
        pairs[pairIndex].aliasValue = 0;
        nbgl_useCaseGenericReview(&contents, "Reject", onReject);
        TEST_ASSERT_EQUAL_INT(1, nb_rejects);
        TEST_ASSERT_NULL(page_callback);

        nbgl_useCaseReview(TYPE_TRANSACTION,
                           &content.content.tagValueConfirm.tagValueList,
                           &C_Warning_64px,
                           "Review",
                           NULL,
                           "Sign",
                           onChoice);
        TEST_ASSERT_EQUAL_INT(1, nb_choices);
        TEST_ASSERT_FALSE(last_choice);
        TEST_ASSERT_NULL(page_callback);
        nb_rejects = 0;
        nb_choices = 0;
    }
}

void test_review_is_rejected_with_too_many_details_pages(void)
{
    // a single char more than the max is enough to be rejected
    checkReviewWithTooLongDetailsIsRejected(MAX_DETAILS_VALUE_LEN + 1, 0);
    checkReviewWithTooLongDetailsIsRejected(MAX_DETAILS_VALUE_LEN + 1, NB_PAIRS - 1);
    checkReviewWithTooLongDetailsIsRejected(MORE_VALUE_SIZE - 1, 0);
}

// A callback may return a reusable static pair: here the review list and the alias list of its
// first pair share the same storage. The first pair has a value too long for the "More" details
// modal, and the alias list only short values. Checking the alias details (calling the alias list
// callback, overwriting the shared pair) used to happen first, so the "More" details check then
// examined the last alias pair instead of the review one, and the review was wrongly accepted.
static nbgl_contentTagValue_t sharedPair;

static nbgl_contentTagValue_t *getSharedReviewPair(uint8_t pairIndex)
{
    sharedPair = pairs[pairIndex - callbackBase];
    return &sharedPair;
}

static nbgl_contentTagValue_t *getSharedAliasListPair(uint8_t pairIndex)
{
    sharedPair = *getAliasListPair(pairIndex);
    return &sharedPair;
}

void test_review_is_rejected_with_too_many_details_pages_and_shared_callback_pair(void)
{
    setMoreValue(MAX_DETAILS_VALUE_LEN + 1);
    buildAliasList();
    useAliasListCallback();
    aliasList.callback = getSharedAliasListPair;
    buildList(NB_PAIRS, true);
    content.content.tagValueConfirm.tagValueList.callback = getSharedReviewPair;
    pairs[0].value                                        = MORE_VALUE;
    extensions[0].aliasType                               = TAG_VALUE_LIST_ALIAS;
    extensions[0].tagValuelist                            = &aliasList;

    nbgl_useCaseGenericReview(&contents, "Reject", onReject);
    TEST_ASSERT_EQUAL_INT(1, nb_rejects);
    TEST_ASSERT_NULL(page_callback);
}

// ============================================================================
// Max number of lines of a value: the smallest of the list and pair ones, and a value of a pair
// with a max always ends with "..." if it doesn't fit, whichever max cuts it
// ============================================================================

void test_tag_value_max_lines(void)
{
    nbgl_contentTagValue_t pair = {0};
    bool                   forceEllipsis;

    // no max for the pair: the list one is used, with the ellipsis setting of the list
    TEST_ASSERT_EQUAL_UINT8(0, layoutGetTagValueMaxLines(0, &pair, &forceEllipsis));
    TEST_ASSERT_FALSE(forceEllipsis);
    TEST_ASSERT_EQUAL_UINT8(5, layoutGetTagValueMaxLines(5, &pair, &forceEllipsis));
    TEST_ASSERT_FALSE(forceEllipsis);

    pair.nbMaxLinesForValue = 3;
    TEST_ASSERT_EQUAL_UINT8(3, layoutGetTagValueMaxLines(0, &pair, &forceEllipsis));
    TEST_ASSERT_TRUE(forceEllipsis);
    TEST_ASSERT_EQUAL_UINT8(3, layoutGetTagValueMaxLines(5, &pair, &forceEllipsis));
    TEST_ASSERT_TRUE(forceEllipsis);
    // the list max is smaller: it cuts the value, still with an ellipsis
    TEST_ASSERT_EQUAL_UINT8(2, layoutGetTagValueMaxLines(2, &pair, &forceEllipsis));
    TEST_ASSERT_TRUE(forceEllipsis);
    // forceEllipsis is optional
    TEST_ASSERT_EQUAL_UINT8(2, layoutGetTagValueMaxLines(2, &pair, NULL));
}

// ============================================================================
// V-142: long report URL in threat report
// ============================================================================

#define REPORT_PROVIDER "Blockaid"

// Starts an advanced review with a threat warning using the given report URL and provider, accepts
// the initial warning, then opens the threat report from the first page of review
static void openThreatReport(const char *reportUrl, const char *provider)
{
    static nbgl_warning_t warning;

    memset(&warning, 0, sizeof(warning));
    warning.predefinedSet   = 1 << W3C_THREAT_DETECTED_WARN;
    warning.reportUrl       = reportUrl;
    warning.reportProvider  = provider;
    warning.providerMessage = "Malicious contract";
    startAdvancedReview(&warning, false);
    TEST_ASSERT_TRUE(warning_choice_drawn);
    layout_callback(warning_choice_token, 1);
    TEST_ASSERT_NOT_NULL(page_callback);

    // first level of security report: a single bar for the threat
    nb_bars = 0;
    page_callback(page_content.topRightToken, 0);
    TEST_ASSERT_EQUAL_UINT8(1, nb_bars);

    // second level: the threat report itself
    qrcode_url         = NULL;
    center_description = NULL;
    modal_header_text  = NULL;
    layout_callback(last_bar_token, 0);
    TEST_ASSERT_NOT_NULL(modal_header_text);
}

// Builds a report URL of the given length
static const char *buildReportUrl(size_t len)
{
    static char url[128];

    TEST_ASSERT_LESS_THAN_size_t(sizeof(url), len);
    memset(url, 'a', len);
    url[len] = '\0';
    return url;
}

void test_threat_report_with_short_url(void)
{
    openThreatReport("example.com/report", REPORT_PROVIDER);
    TEST_ASSERT_EQUAL_STRING("https://example.com/report", qrcode_url);
    TEST_ASSERT_NULL(center_description);
    TEST_ASSERT_EQUAL_STRING(REPORT_PROVIDER " report", modal_header_text);
}

// "https://" + 55 chars fills the whole half of tmpString: the QR Code is complete, but there is
// no room left for the header, so a default text must be used (was out-of-bounds)
void test_threat_report_with_saturating_url(void)
{
    const char *url = buildReportUrl(55);
    char        expected[64];

    snprintf(expected, sizeof(expected), "https://%s", url);
    openThreatReport(url, REPORT_PROVIDER);
    TEST_ASSERT_EQUAL_STRING(expected, qrcode_url);
    TEST_ASSERT_NULL(center_description);
    TEST_ASSERT_EQUAL_STRING("Security report", modal_header_text);
}

// A URL too long to be fully encoded must not be displayed as a truncated QR Code, but as text
void test_threat_report_with_too_long_url(void)
{
    const char *url = buildReportUrl(56);

    openThreatReport(url, REPORT_PROVIDER);
    TEST_ASSERT_NULL(qrcode_url);
    TEST_ASSERT_EQUAL_PTR(url, center_description);
    TEST_ASSERT_EQUAL_STRING(REPORT_PROVIDER " report", modal_header_text);

    openThreatReport(buildReportUrl(100), REPORT_PROVIDER);
    TEST_ASSERT_NULL(qrcode_url);
    TEST_ASSERT_EQUAL_STRING(REPORT_PROVIDER " report", modal_header_text);
}

// A provider too long to fit in the header must lead to a default text
void test_threat_report_with_too_long_provider(void)
{
    openThreatReport("example.com/report", buildReportUrl(60));
    TEST_ASSERT_EQUAL_STRING("https://example.com/report", qrcode_url);
    TEST_ASSERT_EQUAL_STRING("Security report", modal_header_text);
}

// Without report URL, neither QR Code nor URL shall be displayed
void test_threat_report_without_url(void)
{
    openThreatReport(NULL, REPORT_PROVIDER);
    TEST_ASSERT_NULL(qrcode_url);
    TEST_ASSERT_NULL(center_description);
    TEST_ASSERT_EQUAL_STRING(REPORT_PROVIDER " report", modal_header_text);
}

// ============================================================================
// Keyboard
// ============================================================================

#define ENTRY_MAX_LEN 8
#define CANARY        0xA5

// entry buffer of entryMaxLen + 1 bytes, immediately followed by a canary
static struct {
    char    buffer[ENTRY_MAX_LEN + 1];
    uint8_t canary[8];
} entry;

static void on_keyboard_action(void) {}

static void on_keyboard_back(void) {}

// suggestions callback which never masks any key nor proposes any word
static void permissive_suggestions(nbgl_layoutKeyboardContent_t *content, uint32_t *mask)
{
    content->suggestionButtons.nbUsedButtons = 0;
    content->suggestionButtons.nbCandidates  = 0;
    *mask                                    = 0;
}

static void start_keyboard(nbgl_layoutKeyboardContentType_t type)
{
    static const char    *buttons[NB_MAX_SUGGESTION_BUTTONS];
    nbgl_keyboardParams_t params = {
        .type        = type,
        .title       = "Enter text",
        .entryBuffer = entry.buffer,
        .entryMaxLen = ENTRY_MAX_LEN,
        .mode        = MODE_LETTERS,
        .lettersOnly = true,
        .casing      = LOWER_CASE,
    };
    if (type == KEYBOARD_WITH_BUTTON) {
        params.confirmationParams.buttonText       = "Confirm";
        params.confirmationParams.onButtonCallback = on_keyboard_action;
    }
    else {
        params.suggestionParams.buttons               = buttons;
        params.suggestionParams.updateButtonsCallback = permissive_suggestions;
    }
    memset(&entry, CANARY, sizeof(entry));
    nbgl_useCaseKeyboard(&params, on_keyboard_back);
    TEST_ASSERT_NOT_NULL(kbd_callback);
}

static void assert_entry_full_and_canary_intact(void)
{
    TEST_ASSERT_EQUAL_size_t(ENTRY_MAX_LEN, strlen(entry.buffer));
    TEST_ASSERT_EACH_EQUAL_HEX8(CANARY, entry.canary, sizeof(entry.canary));
    TEST_ASSERT_EQUAL_HEX32(0xFFFFFFFF, kbd_mask);
}

void test_keyboard_with_button_stops_at_max_len(void)
{
    start_keyboard(KEYBOARD_WITH_BUTTON);
    for (int i = 0; i < 2 * ENTRY_MAX_LEN; i++) {
        kbd_callback('a');
    }
    assert_entry_full_and_canary_intact();
}

void test_keyboard_with_suggestions_stops_at_max_len(void)
{
    start_keyboard(KEYBOARD_WITH_SUGGESTIONS);
    for (int i = 0; i < 2 * ENTRY_MAX_LEN; i++) {
        kbd_callback('a');
    }
    assert_entry_full_and_canary_intact();
    // removing a character re-enables the letters
    kbd_callback(BACKSPACE_KEY);
    TEST_ASSERT_EQUAL_size_t(ENTRY_MAX_LEN - 1, strlen(entry.buffer));
    TEST_ASSERT_EQUAL_HEX32(0, kbd_mask);
}

// V-141: only tokens of used suggestion buttons must be forwarded to the application
#define FIRST_SUGGESTION_TOKEN 0x40
static uint8_t nb_used_suggestions;
static int     nb_suggestion_selections;
static int     last_suggestion_token;

static void on_suggestion_selected(int token, uint8_t index)
{
    (void) index;
    nb_suggestion_selections++;
    last_suggestion_token = token;
}

static void fixed_suggestions(nbgl_layoutKeyboardContent_t *content, uint32_t *mask)
{
    content->suggestionButtons.nbUsedButtons = nb_used_suggestions;
    content->suggestionButtons.nbCandidates  = nb_used_suggestions;
    *mask                                    = 0;
}

static void start_suggestions_keyboard(void)
{
    static const char    *buttons[NB_MAX_SUGGESTION_BUTTONS];
    nbgl_keyboardParams_t params = {
        .type                                   = KEYBOARD_WITH_SUGGESTIONS,
        .title                                  = "Enter word",
        .entryBuffer                            = entry.buffer,
        .entryMaxLen                            = ENTRY_MAX_LEN,
        .mode                                   = MODE_LETTERS,
        .lettersOnly                            = true,
        .casing                                 = LOWER_CASE,
        .suggestionParams.buttons               = buttons,
        .suggestionParams.firstButtonToken      = FIRST_SUGGESTION_TOKEN,
        .suggestionParams.onButtonCallback      = on_suggestion_selected,
        .suggestionParams.updateButtonsCallback = fixed_suggestions,
    };
    nb_suggestion_selections = 0;
    last_suggestion_token    = -1;
    memset(&entry, CANARY, sizeof(entry));
    nbgl_useCaseKeyboard(&params, on_keyboard_back);
    TEST_ASSERT_NOT_NULL(layout_callback);
}

void test_keyboard_unused_suggestion_tokens_are_ignored(void)
{
    nb_used_suggestions = 0;
    start_suggestions_keyboard();
    // no suggestion at all at start
    for (int i = 0; i < NB_MAX_SUGGESTION_BUTTONS; i++) {
        layout_callback(FIRST_SUGGESTION_TOKEN + i, 0);
    }
    TEST_ASSERT_EQUAL_INT(0, nb_suggestion_selections);

    // after typing, 1 suggestion is proposed
    nb_used_suggestions = 1;
    kbd_callback('a');
    layout_callback(FIRST_SUGGESTION_TOKEN, 0);
    TEST_ASSERT_EQUAL_INT(1, nb_suggestion_selections);
    TEST_ASSERT_EQUAL_INT(FIRST_SUGGESTION_TOKEN, last_suggestion_token);
    for (int i = 1; i < NB_MAX_SUGGESTION_BUTTONS; i++) {
        layout_callback(FIRST_SUGGESTION_TOKEN + i, 0);
    }
    TEST_ASSERT_EQUAL_INT(1, nb_suggestion_selections);

    // after a backspace, no suggestion anymore
    nb_used_suggestions = 0;
    kbd_callback(BACKSPACE_KEY);
    layout_callback(FIRST_SUGGESTION_TOKEN, 0);
    TEST_ASSERT_EQUAL_INT(1, nb_suggestion_selections);
}

void test_keyboard_without_buffer_is_rejected(void)
{
    nbgl_keyboardParams_t params = {
        .type                                = KEYBOARD_WITH_BUTTON,
        .entryBuffer                         = NULL,
        .entryMaxLen                         = ENTRY_MAX_LEN,
        .confirmationParams.onButtonCallback = on_keyboard_action,
    };
    nbgl_useCaseKeyboard(&params, on_keyboard_back);
    TEST_ASSERT_EQUAL_INT(0, nb_keyboards);
}

void test_keyboard_with_zero_max_len_is_rejected(void)
{
    nbgl_keyboardParams_t params = {
        .type                                = KEYBOARD_WITH_BUTTON,
        .entryBuffer                         = entry.buffer,
        .entryMaxLen                         = 0,
        .confirmationParams.onButtonCallback = on_keyboard_action,
    };
    memset(&entry, CANARY, sizeof(entry));
    nbgl_useCaseKeyboard(&params, on_keyboard_back);
    TEST_ASSERT_EQUAL_INT(0, nb_keyboards);
    TEST_ASSERT_EQUAL_HEX8(CANARY, (uint8_t) entry.buffer[0]);
}

// ============================================================================
// Keypad
// ============================================================================

static void on_pin_validate(const uint8_t *content, uint8_t length)
{
    (void) content;
    (void) length;
}

static void on_keypad_back(void) {}

void test_keypad_visible_digits_are_nul_terminated_at_max(void)
{
    nbgl_useCaseKeypad("PIN", 4, KEYPAD_MAX_DIGITS, false, false, on_pin_validate, on_keypad_back);
    TEST_ASSERT_EQUAL_INT(1, nb_keypads);
    TEST_ASSERT_NOT_NULL(keypad_callback);
    for (int i = 0; i < 2 * KEYPAD_MAX_DIGITS; i++) {
        keypad_callback('0' + (i % 10));
    }
    TEST_ASSERT_EQUAL_STRING("012345678901", keypad_text);
}

void test_keypad_too_many_max_digits_is_rejected(void)
{
    nbgl_useCaseKeypad(
        "PIN", 4, KEYPAD_MAX_DIGITS + 1, false, true, on_pin_validate, on_keypad_back);
    TEST_ASSERT_EQUAL_INT(0, nb_keypads);
}

void test_infos_list_with_too_tall_info_is_paginated(void)
{
    static const char *const types[]    = {"Version", "Developer"};
    static const char *const contents[] = {TALL_TEXT, "Ledger"};
    nbgl_content_t           infos      = {.type = INFOS_LIST};
    nbgl_genericContents_t   generic    = {.contentsList = &infos, .nbContents = 1};

    infos.content.infosList.infoTypes    = types;
    infos.content.infosList.infoContents = contents;
    infos.content.infosList.nbInfos      = 2;
    nbgl_useCaseGenericConfiguration("Settings", 0, &generic, onReject);
    TEST_ASSERT_NOT_NULL(page_callback);
    TEST_ASSERT_EQUAL_UINT8(2, page_nav.nbPages);
    TEST_ASSERT_EQUAL(INFOS_LIST, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(1, page_content.infosList.nbInfos);
    TEST_ASSERT_EQUAL_PTR(TALL_TEXT, page_content.infosList.infoContents[0]);
}

void test_switches_list_with_too_tall_switch_is_paginated(void)
{
    static const nbgl_contentSwitch_t switches[] = {
        {.text = TALL_TEXT, .subText = "sub", .initState = OFF_STATE, .token = 1},
        {.text = "Switch",  .subText = "sub", .initState = OFF_STATE, .token = 2}
    };
    nbgl_content_t         list    = {.type = SWITCHES_LIST};
    nbgl_genericContents_t generic = {.contentsList = &list, .nbContents = 1};

    list.content.switchesList.switches   = switches;
    list.content.switchesList.nbSwitches = 2;
    nbgl_useCaseGenericConfiguration("Settings", 0, &generic, onReject);
    TEST_ASSERT_NOT_NULL(page_callback);
    TEST_ASSERT_EQUAL_UINT8(2, page_nav.nbPages);
    TEST_ASSERT_EQUAL(SWITCHES_LIST, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(1, page_content.switchesList.nbSwitches);
    TEST_ASSERT_EQUAL_PTR(TALL_TEXT, page_content.switchesList.switches[0].text);
}

void test_alias_tag_value_list_modal_with_too_tall_pair_is_paginated(void)
{
    // a pair too tall to share a page with another one occupies its own page (a pair too tall to
    // fit even alone is rejected when starting the review, see V-407)
    static const nbgl_contentTagValue_t modalPairs[] = {
        {.item = "Tall",  .value = PAGE_VALUE},
        {.item = "Short", .value = "value"   }
    };
    static const nbgl_contentTagValueList_t modalList = {.pairs = modalPairs, .nbPairs = 2};

    buildList(NB_PAIRS, false);
    extensions[0].aliasType    = TAG_VALUE_LIST_ALIAS;
    extensions[0].tagValuelist = &modalList;
    nbgl_useCaseGenericReview(&contents, "Reject", onReject);
    TEST_ASSERT_NOT_NULL(page_callback);

    modal_pages_expected = true;
    touchAlias(0);
    TEST_ASSERT_NOT_NULL(modal_callback);
    TEST_ASSERT_EQUAL_UINT8(2, modal_nav.nbPages);
    TEST_ASSERT_EQUAL(TAG_VALUE_LIST, modal_content.type);
    TEST_ASSERT_EQUAL_UINT8(1, modal_content.tagValueList.nbPairs);
    TEST_ASSERT_EQUAL_PTR(&modalPairs[0], modal_content.tagValueList.pairs);

    // the second page contains the remaining pair
    modal_callback(modal_nav.navWithButtons.navToken, 1);
    TEST_ASSERT_EQUAL_UINT8(1, modal_content.tagValueList.nbPairs);
    TEST_ASSERT_EQUAL_PTR(&modalPairs[1], modal_content.tagValueList.pairs);
}

// ============================================================================
// V-298: extensions of a paginated INFOS_LIST
// ============================================================================

static const char            *info_types[NB_PAIRS];
static const char            *info_contents[NB_PAIRS];
static nbgl_content_t         infos_content;
static nbgl_genericContents_t infos_generic;

// Builds an INFOS_LIST of NB_PAIRS infos, each one with a unique full value in its extension
static void buildInfosList(bool withExtensions)
{
    for (uint8_t i = 0; i < NB_PAIRS; i++) {
        info_types[i]    = items[i];
        info_contents[i] = aliases[i];
    }
    memset(&infos_content, 0, sizeof(infos_content));
    infos_content.type                             = INFOS_LIST;
    infos_content.content.infosList.nbInfos        = NB_PAIRS;
    infos_content.content.infosList.infoTypes      = info_types;
    infos_content.content.infosList.infoContents   = info_contents;
    infos_content.content.infosList.infoExtensions = extensions;
    infos_content.content.infosList.withExtensions = withExtensions;
}

// Content getter returning a copy of infos_content, as an application filling a temporary
// buffer would do
static void getInfosContent(uint8_t contentIndex, nbgl_content_t *content)
{
    TEST_ASSERT_EQUAL_UINT8(0, contentIndex);
    memcpy(content, &infos_content, sizeof(*content));
}

static void startInfosConfiguration(bool withCallback)
{
    memset(&infos_generic, 0, sizeof(infos_generic));
    if (withCallback) {
        infos_generic.callbackCallNeeded    = true;
        infos_generic.contentGetterCallback = getInfosContent;
    }
    else {
        infos_generic.contentsList = &infos_content;
    }
    infos_generic.nbContents = 1;
    nbgl_useCaseGenericConfiguration("Settings", 0, &infos_generic, onReject);
    TEST_ASSERT_NOT_NULL(page_callback);
    // the list must span several pages for the test to be meaningful
    TEST_ASSERT_GREATER_THAN_UINT8(1, page_nav.nbPages);
}

// Goes through all pages and touches the alias of every info, checking that the modal always
// shows the full value of the touched info. On the last page, also touches beyond the list.
static void checkAllInfoAliases(bool withCallback)
{
    char    msg[64];
    uint8_t firstInfoIdx = 0;
    uint8_t pageIdx      = 0;

    buildInfosList(true);
    startInfosConfiguration(withCallback);

    while (true) {
        snprintf(msg, sizeof(msg), "%s, page %d", withCallback ? "callback" : "array", pageIdx);
        TEST_ASSERT_EQUAL_MESSAGE(INFOS_LIST, page_content.type, msg);
        TEST_ASSERT_GREATER_THAN_UINT8_MESSAGE(0, page_content.infosList.nbInfos, msg);
        TEST_ASSERT_TRUE_MESSAGE(page_content.infosList.withExtensions, msg);
        TEST_ASSERT_EQUAL_PTR_MESSAGE(
            &extensions[firstInfoIdx], page_content.infosList.infoExtensions, msg);

        for (uint8_t i = 0; i < page_content.infosList.nbInfos; i++) {
            modal_title      = NULL;
            modal_full_value = NULL;
            page_callback(page_content.infosList.token, i);
            TEST_ASSERT_EQUAL_STRING_MESSAGE(aliases[firstInfoIdx + i], modal_title, msg);
            TEST_ASSERT_EQUAL_STRING_MESSAGE(full_values[firstInfoIdx + i], modal_full_value, msg);
        }
        firstInfoIdx += page_content.infosList.nbInfos;

        if (pageIdx == page_nav.nbPages - 1) {
            break;
        }
        pageIdx++;
        page_callback(page_nav.navWithButtons.navToken, pageIdx);
    }
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(NB_PAIRS, firstInfoIdx, msg);

    // an alias beyond the end of the list shall not display anything
    modal_title      = NULL;
    modal_full_value = NULL;
    page_callback(page_content.infosList.token, page_content.infosList.nbInfos);
    TEST_ASSERT_EQUAL_PTR_MESSAGE(NO_MODAL_TEXT_DRAWN, modal_title, msg);
    TEST_ASSERT_EQUAL_PTR_MESSAGE(NO_MODAL_TEXT_DRAWN, modal_full_value, msg);
}

void test_infos_list_extensions_on_every_page(void)
{
    checkAllInfoAliases(false);
}

void test_infos_list_extensions_on_every_page_with_callback(void)
{
    checkAllInfoAliases(true);
}

void test_infos_list_without_extensions_has_no_alias(void)
{
    buildInfosList(false);
    startInfosConfiguration(false);
    TEST_ASSERT_EQUAL(INFOS_LIST, page_content.type);
    TEST_ASSERT_FALSE(page_content.infosList.withExtensions);
    TEST_ASSERT_NULL(page_content.infosList.infoExtensions);
}

// ============================================================================
// nbgl_useCaseStatusWithDescription: status page with a description under the message
// ============================================================================

#define STATUS_MESSAGE     "Login request signed"
#define STATUS_DESCRIPTION "example.com\nuser@example.com"

static void onStatusQuit(void)
{
    nb_status_quits++;
}

void test_status_with_description_draws_description(void)
{
    info_page_expected = true;
    nbgl_useCaseStatusWithDescription(STATUS_MESSAGE, STATUS_DESCRIPTION, true, onStatusQuit);

    TEST_ASSERT_EQUAL_PTR(&CHECK_CIRCLE_ICON, info_page.centeredInfo.icon);
    TEST_ASSERT_EQUAL(LARGE_CASE_INFO, info_page.centeredInfo.style);
    TEST_ASSERT_EQUAL_STRING(STATUS_MESSAGE, info_page.centeredInfo.text1);
    TEST_ASSERT_EQUAL_STRING(STATUS_DESCRIPTION, info_page.centeredInfo.text2);
    TEST_ASSERT_NULL(info_page.centeredInfo.text3);
    TEST_ASSERT_EQUAL(0, nb_status_quits);
}

// Without a description, the page must be the one of nbgl_useCaseStatus()
void test_status_without_description_matches_legacy(void)
{
    info_page_expected = true;
    nbgl_useCaseStatus(STATUS_MESSAGE, false, onStatusQuit);
    nbgl_pageInfoDescription_t       legacy_page   = info_page;
    nbgl_screenTickerConfiguration_t legacy_ticker = info_ticker;

    nbgl_useCaseStatusWithDescription(STATUS_MESSAGE, NULL, false, onStatusQuit);

    TEST_ASSERT_EQUAL_PTR(&DENIED_CIRCLE_ICON, info_page.centeredInfo.icon);
    TEST_ASSERT_EQUAL_PTR(legacy_page.centeredInfo.icon, info_page.centeredInfo.icon);
    TEST_ASSERT_EQUAL(legacy_page.centeredInfo.style, info_page.centeredInfo.style);
    TEST_ASSERT_EQUAL_PTR(legacy_page.centeredInfo.text1, info_page.centeredInfo.text1);
    TEST_ASSERT_NULL(legacy_page.centeredInfo.text2);
    TEST_ASSERT_NULL(info_page.centeredInfo.text2);
    TEST_ASSERT_EQUAL_STRING(legacy_page.tapActionText, info_page.tapActionText);
    TEST_ASSERT_EQUAL(legacy_page.tapActionToken, info_page.tapActionToken);
    TEST_ASSERT_EQUAL(legacy_page.tuneId, info_page.tuneId);
    TEST_ASSERT_EQUAL_PTR(legacy_ticker.tickerCallback, info_ticker.tickerCallback);
    TEST_ASSERT_EQUAL(legacy_ticker.tickerValue, info_ticker.tickerValue);
    TEST_ASSERT_EQUAL(legacy_ticker.tickerIntervale, info_ticker.tickerIntervale);
}

// The status page must still close after STATUS_SCREEN_DURATION, calling the quit callback
void test_status_with_description_ticker_calls_quit_callback(void)
{
    info_page_expected = true;
    nbgl_useCaseStatusWithDescription(STATUS_MESSAGE, STATUS_DESCRIPTION, true, onStatusQuit);

    TEST_ASSERT_EQUAL(STATUS_SCREEN_DURATION, info_ticker.tickerValue);
    TEST_ASSERT_EQUAL(0, info_ticker.tickerIntervale);
    TEST_ASSERT_NOT_NULL(info_ticker.tickerCallback);
    info_ticker.tickerCallback();
    TEST_ASSERT_EQUAL(1, nb_status_quits);
}

// A tap on the status page must still dismiss it, calling the quit callback
void test_status_with_description_tap_calls_quit_callback(void)
{
    info_page_expected = true;
    nbgl_useCaseStatusWithDescription(STATUS_MESSAGE, STATUS_DESCRIPTION, true, onStatusQuit);

    TEST_ASSERT_NOT_NULL(info_page.tapActionText);
    TEST_ASSERT_NOT_NULL(info_callback);
    info_callback(info_page.tapActionToken, 0);
    TEST_ASSERT_EQUAL(1, nb_status_quits);
}

// ============================================================================
// nbgl_useCaseGenericReviewWithTitle
// ============================================================================

#define REVIEW_TITLE "Review title"

// The title is drawn without a back arrow: the footer already has the reject button
void test_generic_review_with_title_has_no_back_arrow(void)
{
    buildList(NB_PAIRS, false);
    nbgl_useCaseGenericReviewWithTitle(&contents, REVIEW_TITLE, "Reject", onReject);

    TEST_ASSERT_NOT_NULL(page_callback);
    TEST_ASSERT_EQUAL_STRING(REVIEW_TITLE, page_content.title);
    TEST_ASSERT_EQUAL_UINT8(NBGL_INVALID_TOKEN, page_content.titleToken);
    TEST_ASSERT_EQUAL_STRING("Reject", page_nav.navWithButtons.quitText);
}

// Without a title, the review is drawn as by nbgl_useCaseGenericReview()
void test_generic_review_without_title_matches_legacy(void)
{
    buildList(NB_PAIRS, false);
    nbgl_useCaseGenericReview(&contents, "Reject", onReject);
    nbgl_pageContent_t legacy = page_content;

    nbgl_useCaseGenericReviewWithTitle(&contents, NULL, "Reject", onReject);
    TEST_ASSERT_NULL(page_content.title);
    TEST_ASSERT_NULL(legacy.title);
    TEST_ASSERT_EQUAL(legacy.type, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(legacy.titleToken, page_content.titleToken);
}

// The settings title keeps its back arrow, which quits
void test_generic_settings_title_keeps_back_arrow(void)
{
    static const nbgl_contentSwitch_t switches[] = {
        {.text = "Switch", .subText = "sub", .initState = OFF_STATE, .token = 1}
    };
    nbgl_content_t         list    = {.type = SWITCHES_LIST};
    nbgl_genericContents_t generic = {.contentsList = &list, .nbContents = 1};

    list.content.switchesList.switches   = switches;
    list.content.switchesList.nbSwitches = 1;
    nbgl_useCaseGenericSettings("App", 0, &generic, NULL, onReject);

    TEST_ASSERT_EQUAL_STRING("App", page_content.title);
    TEST_ASSERT_NOT_EQUAL(NBGL_INVALID_TOKEN, page_content.titleToken);
    page_callback(page_content.titleToken, 0);
    TEST_ASSERT_EQUAL_INT(1, nb_rejects);
}

// Number of pages of a review of the first nbPairs pairs, with or without a title
static uint8_t nbReviewPages(uint8_t nbPairs, const char *title)
{
    buildList(NB_PAIRS, false);
    content.content.tagValueConfirm.tagValueList.nbPairs = nbPairs;
    memset(&page_nav, 0, sizeof(page_nav));
    nbgl_useCaseGenericReviewWithTitle(&contents, title, "Reject", onReject);
    return page_nav.nbPages;
}

// The title header takes height from the pairs: some reviews need one more page with it
void test_generic_review_with_title_counts_the_header(void)
{
    bool moreWithTitle = false;

    for (uint8_t nbPairs = 1; nbPairs <= NB_PAIRS; nbPairs++) {
        uint8_t withoutTitle = nbReviewPages(nbPairs, NULL);
        uint8_t withTitle    = nbReviewPages(nbPairs, REVIEW_TITLE);

        TEST_ASSERT_GREATER_OR_EQUAL_UINT8(withoutTitle, withTitle);
        moreWithTitle |= (withTitle > withoutTitle);
    }
    TEST_ASSERT_TRUE(moreWithTitle);
}

// height of a pair with a tag and a value on a single line each
#define ONE_LINE_PAIR_HEIGHT (TEXT_HEIGHT + TAG_VALUE_INTERVALE + TEXT_HEIGHT)
// height for the pairs of a page with a title
#define TITLED_AREA_HEIGHT \
    (TAG_VALUE_AREA_HEIGHT - (TOUCHABLE_HEADER_BAR_HEIGHT - SMALL_CENTERING_HEADER))

// a CUSTOM_HEIGHT_TAG pair, then single line pairs
static nbgl_contentTagValue_t custom_pairs[] = {
    {.item = CUSTOM_HEIGHT_TAG, .value = "value"},
    {.item = "Tag",             .value = "value"},
    {.item = "Tag",             .value = "value"}
};

// Starts a review of the given pairs, with the given title and details button text
static void startCustomReview(nbgl_contentTagValue_t *reviewPairs,
                              uint8_t                 nbPairs,
                              const char             *title,
                              const char             *detailsText)
{
    memset(&content, 0, sizeof(content));
    content.type                                         = TAG_VALUE_CONFIRM;
    content.content.tagValueConfirm.tagValueList.pairs   = reviewPairs;
    content.content.tagValueConfirm.tagValueList.nbPairs = nbPairs;
    content.content.tagValueConfirm.detailsButtonText    = detailsText;
    content.content.tagValueConfirm.detailsButtonToken   = CONFIRMATION_TOKEN + 1;
    content.content.tagValueConfirm.confirmationText     = "Confirm";
    content.content.tagValueConfirm.confirmationToken    = CONFIRMATION_TOKEN;
    content.content.tagValueConfirm.cancelText           = "Cancel";
    content.content.tagValueConfirm.cancelToken          = CANCEL_TOKEN;
    contents.callbackCallNeeded                          = false;
    contents.contentsList                                = &content;
    contents.nbContents                                  = 1;
    memset(&page_nav, 0, sizeof(page_nav));
    nbgl_useCaseGenericReviewWithTitle(&contents, title, "Reject", onReject);
}

// Sets the custom tag so that the first 2 pairs of custom_pairs end 1 px before the given height,
// the first one starting after the given margin
static void fillWithFirst2Pairs(uint16_t height, uint16_t firstMargin)
{
    custom_tag_height = height - 1 - firstMargin - (TAG_VALUE_INTERVALE + TEXT_HEIGHT)
                        - INTER_TAG_VALUE_MARGIN - ONE_LINE_PAIR_HEIGHT;
}

// Below the title separation line, the first pair is drawn after INTER_TAG_VALUE_MARGIN, not
// PRE_TAG_VALUE_MARGIN
void test_generic_review_with_title_counts_the_first_pair_margin(void)
{
    // the pairs fit to the pixel with the margin drawn
    fillWithFirst2Pairs(TITLED_AREA_HEIGHT, INTER_TAG_VALUE_MARGIN);
    startCustomReview(custom_pairs, 3, REVIEW_TITLE, NULL);
    TEST_ASSERT_EQUAL(TAG_VALUE_LIST, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(2, page_content.tagValueList.nbPairs);

    // they would only fit with PRE_TAG_VALUE_MARGIN (smaller on this device)
    TEST_ASSERT_GREATER_THAN_UINT16(PRE_TAG_VALUE_MARGIN, INTER_TAG_VALUE_MARGIN);
    fillWithFirst2Pairs(TITLED_AREA_HEIGHT, PRE_TAG_VALUE_MARGIN);
    startCustomReview(custom_pairs, 3, REVIEW_TITLE, NULL);
    TEST_ASSERT_EQUAL(TAG_VALUE_LIST, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(1, page_content.tagValueList.nbPairs);
}

// last line of the pairs with the confirmation button alone: the button is centered in the
// up-footer, so the pairs may use the margin above it, down to a TAG_VALUE_INTERVALE gap
#define CONFIRMATION_ONLY_LIMIT                      \
    (TAG_VALUE_AREA_HEIGHT - UP_FOOTER_BUTTON_HEIGHT \
     + (UP_FOOTER_BUTTON_HEIGHT - BUTTON_DIAMETER) / 2 - TAG_VALUE_INTERVALE)
// last line of the pairs with a details button above the confirmation one
#define CONFIRMATION_DETAILS_LIMIT \
    (TAG_VALUE_AREA_HEIGHT - UP_FOOTER_BUTTON_HEIGHT - SMALL_BUTTON_HEIGHT - BUTTON_MARGIN_Y)

// Sets the custom tag so that the first 2 pairs of custom_pairs, without title, end at the given
// height
static void endFirst2PairsAt(uint16_t height)
{
    fillWithFirst2Pairs(height + 1, PRE_TAG_VALUE_MARGIN);
}

// The pairs may use the margin above the confirmation button alone, but not 1 px more
void test_generic_review_uses_the_margin_above_the_confirmation_button(void)
{
    TEST_ASSERT_GREATER_THAN_UINT16(TAG_VALUE_AREA_HEIGHT - UP_FOOTER_BUTTON_HEIGHT,
                                    CONFIRMATION_ONLY_LIMIT);

    endFirst2PairsAt(CONFIRMATION_ONLY_LIMIT);
    startCustomReview(custom_pairs, 2, NULL, NULL);
    TEST_ASSERT_EQUAL_UINT8(1, page_nav.nbPages);
    TEST_ASSERT_EQUAL(TAG_VALUE_CONFIRM, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(2, page_content.tagValueConfirm.tagValueList.nbPairs);

    endFirst2PairsAt(CONFIRMATION_ONLY_LIMIT + 1);
    startCustomReview(custom_pairs, 2, NULL, NULL);
    TEST_ASSERT_EQUAL_UINT8(2, page_nav.nbPages);
    TEST_ASSERT_EQUAL(TAG_VALUE_LIST, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(1, page_content.tagValueList.nbPairs);
}

// With a details button, the pairs get no margin above the buttons
void test_generic_review_details_button_leaves_no_margin(void)
{
    endFirst2PairsAt(CONFIRMATION_DETAILS_LIMIT);
    startCustomReview(custom_pairs, 2, NULL, "Details");
    TEST_ASSERT_EQUAL_UINT8(1, page_nav.nbPages);

    endFirst2PairsAt(CONFIRMATION_DETAILS_LIMIT + 1);
    startCustomReview(custom_pairs, 2, NULL, "Details");
    TEST_ASSERT_EQUAL_UINT8(2, page_nav.nbPages);
}

// The details button of the last page is drawn above the confirmation one
void test_generic_review_counts_the_details_button_with_the_confirmation(void)
{
    // the pairs fit to the pixel with the confirmation button alone
    endFirst2PairsAt(CONFIRMATION_ONLY_LIMIT);
    startCustomReview(custom_pairs, 2, NULL, NULL);
    TEST_ASSERT_EQUAL_UINT8(1, page_nav.nbPages);

    startCustomReview(custom_pairs, 2, NULL, "Details");
    TEST_ASSERT_EQUAL_UINT8(2, page_nav.nbPages);
    TEST_ASSERT_EQUAL(TAG_VALUE_LIST, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(1, page_content.tagValueList.nbPairs);
}

// The details button is only drawn in the last page: the pages before keep their full height
void test_generic_review_details_button_keeps_the_previous_pages_full(void)
{
    fillWithFirst2Pairs(TAG_VALUE_AREA_HEIGHT, PRE_TAG_VALUE_MARGIN);
    startCustomReview(custom_pairs, 3, NULL, NULL);
    TEST_ASSERT_EQUAL(TAG_VALUE_LIST, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(2, page_content.tagValueList.nbPairs);

    startCustomReview(custom_pairs, 3, NULL, "Details");
    TEST_ASSERT_EQUAL(TAG_VALUE_LIST, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(2, page_content.tagValueList.nbPairs);
}

// #135: the last pair, alone and too tall to share its page with the buttons, is drawn in a page of
// its own, and the buttons in the next one

// Sets the custom tag so that the custom pair alone ends 1 px before the end of a page without
// title
static void fillWithCustomPair(void)
{
    custom_tag_height
        = TAG_VALUE_AREA_HEIGHT - 1 - PRE_TAG_VALUE_MARGIN - (TAG_VALUE_INTERVALE + TEXT_HEIGHT);
}

static void assertPairPage(nbgl_contentTagValue_t *pair)
{
    TEST_ASSERT_EQUAL(TAG_VALUE_LIST, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(1, page_content.tagValueList.nbPairs);
    TEST_ASSERT_EQUAL_PTR(pair, page_content.tagValueList.pairs);
}

static void assertButtonsPage(void)
{
    TEST_ASSERT_EQUAL(TAG_VALUE_CONFIRM, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(0, page_content.tagValueConfirm.tagValueList.nbPairs);
    TEST_ASSERT_EQUAL_STRING("Confirm", page_content.tagValueConfirm.confirmationText);
}

void test_generic_review_lone_last_pair_too_tall_for_the_buttons(void)
{
    fillWithCustomPair();
    startCustomReview(custom_pairs, 1, NULL, NULL);
    TEST_ASSERT_EQUAL_UINT8(2, page_nav.nbPages);
    assertPairPage(&custom_pairs[0]);

    page_callback(page_nav.navWithButtons.navToken, 1);
    assertButtonsPage();

    page_callback(page_nav.navWithButtons.navToken, 0);
    assertPairPage(&custom_pairs[0]);
}

void test_generic_review_lone_last_pair_too_tall_for_the_page(void)
{
    nbgl_contentTagValue_t longPair = {.item = "Tag", .value = LONG_VALUE};

    startCustomReview(&longPair, 1, NULL, NULL);
    TEST_ASSERT_EQUAL_UINT8(2, page_nav.nbPages);
    TEST_ASSERT_EQUAL(TAG_VALUE_DETAILS, page_content.type);
    TEST_ASSERT_EQUAL_STRING("More", page_content.tagValueDetails.detailsButtonText);

    page_callback(page_nav.navWithButtons.navToken, 1);
    assertButtonsPage();
}

void test_generic_review_lone_last_pair_after_other_pages(void)
{
    nbgl_contentTagValue_t twoPairs[] = {
        {.item = "Tag",             .value = "value"},
        {.item = CUSTOM_HEIGHT_TAG, .value = "value"}
    };

    fillWithCustomPair();
    startCustomReview(twoPairs, 2, NULL, NULL);
    TEST_ASSERT_EQUAL_UINT8(3, page_nav.nbPages);
    assertPairPage(&twoPairs[0]);

    page_callback(page_nav.navWithButtons.navToken, 1);
    assertPairPage(&twoPairs[1]);
    page_callback(page_nav.navWithButtons.navToken, 2);
    assertButtonsPage();

    page_callback(page_nav.navWithButtons.navToken, 1);
    assertPairPage(&twoPairs[1]);
    page_callback(page_nav.navWithButtons.navToken, 0);
    assertPairPage(&twoPairs[0]);
}

// The "More" page of a pair alone in its page leaves room for the button, below a title too
void test_generic_review_lone_last_pair_more_button_fits_below_a_title(void)
{
    nbgl_contentTagValue_t longPair = {.item = CUSTOM_HEIGHT_TAG, .value = LONG_VALUE};
    uint16_t               pairHeightWithoutValue = 4 * TEXT_HEIGHT + TAG_VALUE_INTERVALE;
    uint16_t               buttonHeight           = SMALL_BUTTON_HEIGHT + BUTTON_MARGIN_Y;

    // with the review limit, the button would be drawn under the footer
    TEST_ASSERT_GREATER_THAN_UINT16(
        TITLED_AREA_HEIGHT,
        INTER_TAG_VALUE_MARGIN + pairHeightWithoutValue
            + (NB_MAX_LINES_IN_REVIEW - NB_LINES_FOR_DETAILS_BUTTON) * TEXT_HEIGHT + buttonHeight);

    custom_tag_height = 4 * TEXT_HEIGHT;
    startCustomReview(&longPair, 1, REVIEW_TITLE, NULL);
    TEST_ASSERT_EQUAL(TAG_VALUE_DETAILS, page_content.type);
    uint8_t nbLines = page_content.tagValueDetails.tagValueList.nbMaxLinesForValue
                      - NB_LINES_FOR_DETAILS_BUTTON;
    TEST_ASSERT_GREATER_OR_EQUAL_UINT8(1, nbLines);
    TEST_ASSERT_LESS_OR_EQUAL_UINT16(
        TITLED_AREA_HEIGHT,
        INTER_TAG_VALUE_MARGIN + pairHeightWithoutValue + nbLines * TEXT_HEIGHT + buttonHeight);

    // the review limit is kept when it fits
    nbgl_contentTagValue_t shortTagPair = {.item = "Tag", .value = LONG_VALUE};
    startCustomReview(&shortTagPair, 1, NULL, NULL);
    TEST_ASSERT_EQUAL(TAG_VALUE_DETAILS, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(NB_MAX_LINES_IN_REVIEW,
                            page_content.tagValueDetails.tagValueList.nbMaxLinesForValue);
}

// a pair per page, the last one too tall to share its page with the buttons
static nbgl_contentTagValue_t one_pair_per_page[UINT8_MAX];

static void startOnePairPerPageReview(uint8_t nbPairs)
{
    for (uint8_t i = 0; i < nbPairs; i++) {
        one_pair_per_page[i]
            = (nbgl_contentTagValue_t){.item  = (i == (nbPairs - 1)) ? CUSTOM_HEIGHT_TAG : "Tag",
                                       .value = "value",
                                       .forcePageStart = 1};
    }
    fillWithCustomPair();
    startCustomReview(one_pair_per_page, nbPairs, NULL, NULL);
}

// The last pair only gets a page of its own if the page count can't wrap
void test_generic_review_lone_last_pair_split_keeps_the_page_count(void)
{
    // the split gives the 255th page
    startOnePairPerPageReview(UINT8_MAX - 1);
    TEST_ASSERT_EQUAL_UINT8(UINT8_MAX, page_nav.nbPages);
    page_callback(page_nav.navWithButtons.navToken, UINT8_MAX - 2);
    assertPairPage(&one_pair_per_page[UINT8_MAX - 2]);
    page_callback(page_nav.navWithButtons.navToken, UINT8_MAX - 1);
    assertButtonsPage();

    // it would give a 256th one: the pair stays with the buttons
    startOnePairPerPageReview(UINT8_MAX);
    TEST_ASSERT_EQUAL_UINT8(UINT8_MAX, page_nav.nbPages);
    page_callback(page_nav.navWithButtons.navToken, UINT8_MAX - 1);
    TEST_ASSERT_EQUAL(TAG_VALUE_CONFIRM, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(1, page_content.tagValueConfirm.tagValueList.nbPairs);
    TEST_ASSERT_EQUAL_PTR(&one_pair_per_page[UINT8_MAX - 1],
                          page_content.tagValueConfirm.tagValueList.pairs);
}

// A pair too tall for a page before the last one, because of the title, gets "More", with the
// lines fitting below the title
void test_generic_review_tall_pair_before_the_last_page_gets_more_below_a_title(void)
{
    nbgl_contentTagValue_t twoPairs[] = {
        {.item = CUSTOM_HEIGHT_TAG, .value = MORE_VALUE},
        {.item = "Tag",             .value = "value"   }
    };
    uint16_t pairHeightWithoutValue = 4 * TEXT_HEIGHT + TAG_VALUE_INTERVALE;

    custom_tag_height = 4 * TEXT_HEIGHT;
    setMoreValue(NB_MAX_LINES_IN_REVIEW * getNbCharsPerLine(LARGE_MEDIUM_FONT));

    // without title, the first pair fits in its page
    startCustomReview(twoPairs, 2, NULL, NULL);
    TEST_ASSERT_EQUAL_UINT8(2, page_nav.nbPages);
    assertPairPage(&twoPairs[0]);

    // with it, it gets "More"
    startCustomReview(twoPairs, 2, REVIEW_TITLE, NULL);
    TEST_ASSERT_EQUAL_UINT8(2, page_nav.nbPages);
    TEST_ASSERT_EQUAL(TAG_VALUE_DETAILS, page_content.type);
    TEST_ASSERT_EQUAL_STRING("More", page_content.tagValueDetails.detailsButtonText);
    TEST_ASSERT_EQUAL_PTR(&twoPairs[0], page_content.tagValueDetails.tagValueList.pairs);
    uint8_t nbLines = page_content.tagValueDetails.tagValueList.nbMaxLinesForValue
                      - NB_LINES_FOR_DETAILS_BUTTON;
    TEST_ASSERT_LESS_OR_EQUAL_UINT16(TITLED_AREA_HEIGHT,
                                     INTER_TAG_VALUE_MARGIN + pairHeightWithoutValue
                                         + nbLines * TEXT_HEIGHT + SMALL_BUTTON_HEIGHT
                                         + BUTTON_MARGIN_Y);

    page_callback(page_nav.navWithButtons.navToken, 1);
    TEST_ASSERT_EQUAL(TAG_VALUE_CONFIRM, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(1, page_content.tagValueConfirm.tagValueList.nbPairs);
    TEST_ASSERT_EQUAL_PTR(&twoPairs[1], page_content.tagValueConfirm.tagValueList.pairs);
}

// A centered info pair before the last page is still drawn as before (flagged by the page split,
// but not too tall)
void test_generic_review_centered_pair_before_the_last_page_is_drawn(void)
{
    nbgl_contentTagValue_t twoPairs[] = {
        {.item = "Centered", .value = "value", .centeredInfo = 1},
        {.item = "Tag", .value = "value"}
    };

    startCustomReview(twoPairs, 2, NULL, NULL);
    TEST_ASSERT_EQUAL_UINT8(2, page_nav.nbPages);
    assertPairPage(&twoPairs[0]);

    page_callback(page_nav.navWithButtons.navToken, 1);
    TEST_ASSERT_EQUAL(TAG_VALUE_CONFIRM, page_content.type);
    TEST_ASSERT_EQUAL_UINT8(1, page_content.tagValueConfirm.tagValueList.nbPairs);
    TEST_ASSERT_EQUAL_PTR(&twoPairs[1], page_content.tagValueConfirm.tagValueList.pairs);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_alias_shows_touched_pair_on_every_page);
    RUN_TEST(test_alias_shows_touched_pair_on_every_page_with_callback);
    RUN_TEST(test_alias_shows_touched_pair_on_every_page_with_callback_base);
    RUN_TEST(test_alias_shows_touched_pair_with_callback_base_at_uint8_limit);
    RUN_TEST(test_generic_review_is_rejected_on_callback_index_overflow);
    RUN_TEST(test_review_is_rejected_on_callback_index_overflow);
    RUN_TEST(test_generic_review_is_rejected_on_missing_callback_pair);
    RUN_TEST(test_review_is_rejected_on_missing_callback_pair);
    RUN_TEST(test_review_is_rejected_without_callback);
    RUN_TEST(test_review_is_displayed_when_callback_pair_is_missing_after_start);
    RUN_TEST(test_page_shows_empty_pair_when_callback_pair_is_missing_while_drawing);
    RUN_TEST(test_review_is_rejected_without_list);
    RUN_TEST(test_review_is_rejected_with_empty_list);
    RUN_TEST(test_generic_review_is_rejected_with_empty_list);
    RUN_TEST(test_streaming_review_is_rejected_without_list);
    RUN_TEST(test_alias_without_extension_shows_nothing);
    RUN_TEST(test_alias_without_extension_shows_nothing_with_callback);
    RUN_TEST(test_review_spans_at_least_three_pages);
    RUN_TEST(test_address_review_with_empty_list_is_displayed);
    RUN_TEST(test_address_review_without_list_is_displayed);
    RUN_TEST(test_address_review_is_rejected_without_callback);
    RUN_TEST(test_address_review_keeps_fitting_extras_next_to_the_address);
    RUN_TEST(test_address_review_at_max_length_is_fully_displayed);
    RUN_TEST(test_address_review_over_max_length_is_rejected);
    RUN_TEST(test_address_review_with_overflowed_nb_pages_is_rejected);
    RUN_TEST(test_address_review_without_address_is_rejected);
    RUN_TEST(test_info_only_warning_is_displayed_before_review);
    RUN_TEST(test_info_only_warning_can_be_rejected);
    RUN_TEST(test_info_only_warning_is_displayed_before_streaming_review);
    RUN_TEST(test_info_only_warning_can_be_rejected_in_streaming_review);
    RUN_TEST(test_empty_warning_starts_review_directly);
    RUN_TEST(test_review_details_only_warning_is_accessible);
    RUN_TEST(test_review_details_without_icon_uses_warning_icon);
    RUN_TEST(test_review_details_after_initial_warning);
    RUN_TEST(test_no_warning_no_review_details_button);
    RUN_TEST(test_predefined_warning_without_custom_fields);
    RUN_TEST(test_predefined_warning_takes_precedence_over_custom_fields);
    RUN_TEST(test_gated_signing_only_warning_is_displayed_before_review);
    RUN_TEST(test_gated_signing_only_warning_can_be_rejected);
    RUN_TEST(test_threat_takes_precedence_over_risk);
    RUN_TEST(test_sign_prefix);
    RUN_TEST(test_pair_max_lines_shares_page);
    RUN_TEST(test_no_pair_max_lines_uses_details_page);
    RUN_TEST(test_alias_list_modal_pages_fit);
    RUN_TEST(test_alias_list_modal_pair_filling_page_has_its_page);
    RUN_TEST(test_alias_list_modal_with_callback);
    RUN_TEST(test_alias_list_modal_with_callback_pair_filling_page);
    RUN_TEST(test_alias_list_modal_31_32_33_pages);
    RUN_TEST(test_alias_list_modal_max_pages);
    RUN_TEST(test_alias_list_modal_many_pages_of_several_pairs);
    RUN_TEST(test_review_is_rejected_on_missing_alias_list_callback_pair);
    RUN_TEST(test_review_is_rejected_without_alias_list_callback);
    RUN_TEST(test_review_is_rejected_on_alias_list_callback_index_overflow);
    RUN_TEST(test_review_is_rejected_without_alias_list);
    RUN_TEST(test_review_is_rejected_with_empty_alias_list);
    RUN_TEST(test_review_is_rejected_with_too_long_alias_pair);
    RUN_TEST(test_review_is_rejected_with_too_long_alias_pair_tag);
    RUN_TEST(test_review_with_alias_pair_limited_by_application_is_accepted);
    RUN_TEST(test_review_with_alias_list_at_uint8_limit_is_accepted);
    RUN_TEST(test_review_is_rejected_without_alias_info_list);
    RUN_TEST(test_review_is_rejected_with_empty_alias_info_list);
    RUN_TEST(test_review_list_pages_split_with_drawn_font);
    RUN_TEST(test_review_confirm_pages_split_with_drawn_font);
    RUN_TEST(test_more_details_pages_show_whole_value);
    RUN_TEST(test_more_details_with_max_pages_shows_whole_value);
    RUN_TEST(test_review_is_rejected_with_too_many_details_pages);
    RUN_TEST(test_review_is_rejected_with_too_many_details_pages_and_shared_callback_pair);
    RUN_TEST(test_tag_value_max_lines);
    RUN_TEST(test_threat_report_with_short_url);
    RUN_TEST(test_threat_report_with_saturating_url);
    RUN_TEST(test_threat_report_with_too_long_url);
    RUN_TEST(test_threat_report_with_too_long_provider);
    RUN_TEST(test_threat_report_without_url);
    RUN_TEST(test_keyboard_with_button_stops_at_max_len);
    RUN_TEST(test_keyboard_with_suggestions_stops_at_max_len);
    RUN_TEST(test_keyboard_unused_suggestion_tokens_are_ignored);
    RUN_TEST(test_keyboard_without_buffer_is_rejected);
    RUN_TEST(test_keyboard_with_zero_max_len_is_rejected);
    RUN_TEST(test_keypad_visible_digits_are_nul_terminated_at_max);
    RUN_TEST(test_keypad_too_many_max_digits_is_rejected);
    RUN_TEST(test_infos_list_with_too_tall_info_is_paginated);
    RUN_TEST(test_switches_list_with_too_tall_switch_is_paginated);
    RUN_TEST(test_alias_tag_value_list_modal_with_too_tall_pair_is_paginated);
    RUN_TEST(test_infos_list_extensions_on_every_page);
    RUN_TEST(test_infos_list_extensions_on_every_page_with_callback);
    RUN_TEST(test_infos_list_without_extensions_has_no_alias);
    RUN_TEST(test_status_with_description_draws_description);
    RUN_TEST(test_status_without_description_matches_legacy);
    RUN_TEST(test_status_with_description_ticker_calls_quit_callback);
    RUN_TEST(test_status_with_description_tap_calls_quit_callback);
    RUN_TEST(test_generic_review_with_title_has_no_back_arrow);
    RUN_TEST(test_generic_review_without_title_matches_legacy);
    RUN_TEST(test_generic_settings_title_keeps_back_arrow);
    RUN_TEST(test_generic_review_with_title_counts_the_header);
    RUN_TEST(test_generic_review_uses_the_margin_above_the_confirmation_button);
    RUN_TEST(test_generic_review_details_button_leaves_no_margin);
    RUN_TEST(test_generic_review_counts_the_details_button_with_the_confirmation);
    RUN_TEST(test_generic_review_with_title_counts_the_first_pair_margin);
    RUN_TEST(test_generic_review_details_button_keeps_the_previous_pages_full);
    RUN_TEST(test_generic_review_lone_last_pair_too_tall_for_the_buttons);
    RUN_TEST(test_generic_review_lone_last_pair_too_tall_for_the_page);
    RUN_TEST(test_generic_review_lone_last_pair_after_other_pages);
    RUN_TEST(test_generic_review_lone_last_pair_more_button_fits_below_a_title);
    RUN_TEST(test_generic_review_lone_last_pair_split_keeps_the_page_count);
    RUN_TEST(test_generic_review_tall_pair_before_the_last_page_gets_more_below_a_title);
    RUN_TEST(test_generic_review_centered_pair_before_the_last_page_is_drawn);
    return UNITY_END();
}
