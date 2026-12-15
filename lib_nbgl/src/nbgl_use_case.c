/**
 * @file nbgl_use_case.c
 * @brief Implementation of typical pages (or sets of pages) for Applications
 */

#ifdef NBGL_USE_CASE
#ifdef HAVE_SE_TOUCH
/*********************
 *      INCLUDES
 *********************/
#include <string.h>
#include <stdio.h>
#include "nbgl_debug.h"
#include "nbgl_use_case.h"
#include "nbgl_layout_internal.h"
#include "glyphs.h"
#include "os_io_seph_ux.h"
#include "os_pic.h"
#include "os_print.h"
#include "os_helpers.h"

/*********************
 *      DEFINES
 *********************/

/* Defines for definition and usage of genericContextPagesInfo */
#define PAGE_NB_ELEMENTS_BITS            3
#define GET_PAGE_NB_ELEMENTS(pageData)   ((pageData) &0x07)
#define SET_PAGE_NB_ELEMENTS(nbElements) ((nbElements) &0x07)

#define PAGE_FLAG_BITS          1
#define GET_PAGE_FLAG(pageData) (((pageData) &0x08) >> 3)
#define SET_PAGE_FLAG(flag)     (((flag) &0x01) << 3)

#define PAGE_DATA_BITS  (PAGE_NB_ELEMENTS_BITS + PAGE_FLAG_BITS)
#define PAGES_PER_UINT8 (8 / PAGE_DATA_BITS)
#define SET_PAGE_DATA(pageIdx, pageData)             \
    (pagesData[pageIdx / PAGES_PER_UINT8] = pageData \
                                            << ((pageIdx % PAGES_PER_UINT8) * PAGE_DATA_BITS))

#define MAX_PAGE_NB 256

/* Alias to clarify usage of genericContext hasStartingContent and hasFinishingContent feature */
#define STARTING_CONTENT  localContentsList[0]
#define FINISHING_CONTENT localContentsList[1]

/* max number of lines for address under QR Code */
#define QRCODE_NB_MAX_LINES     3
/* max number of char for reduced QR Code address */
#define QRCODE_REDUCED_ADDR_LEN 128

/* maximum number of pairs in a page of address confirm */
#define ADDR_VERIF_NB_PAIRS 3

// macros to ease access to shared contexts
#define sharedContext        genericContext.sharedCtx
#define keypadContext        sharedContext.keypad
#define keyboardContext      sharedContext.keyboard
#define reviewWithWarnCtx    sharedContext.reviewWithWarning
#define choiceWithDetailsCtx sharedContext.choiceWithDetails

/* max length of the string displaying the description of the Web3 Checks report */
#define W3C_DESCRIPTION_MAX_LEN 128

/**********************
 *      TYPEDEFS
 **********************/
enum {
    BACK_TOKEN = 0,
    NEXT_TOKEN,
    QUIT_TOKEN,
    NAV_TOKEN,
    MODAL_NAV_TOKEN,
    SKIP_TOKEN,
    CONTINUE_TOKEN,
    ADDRESS_QRCODE_BUTTON_TOKEN,
    ACTION_BUTTON_TOKEN,
    CHOICE_TOKEN,
    DETAILS_BUTTON_TOKEN,
    CONFIRM_TOKEN,
    REJECT_TOKEN,
    VALUE_ALIAS_TOKEN,
    INFO_ALIAS_TOKEN,
    INFOS_TIP_BOX_TOKEN,
    BLIND_WARNING_TOKEN,
    WARNING_BUTTON_TOKEN,
    CHOICE_DETAILS_TOKEN,
    TIP_BOX_TOKEN,
    QUIT_TIPBOX_MODAL_TOKEN,
    WARNING_CHOICE_TOKEN,
    DISMISS_QR_TOKEN,
    DISMISS_WARNING_TOKEN,
    DISMISS_DETAILS_TOKEN,
    PRELUDE_CHOICE_TOKEN,
    KEYBOARD_BUTTON_TOKEN,
    KEYBOARD_CROSS_TOKEN,
    FIRST_WARN_BAR_TOKEN,
    LAST_WARN_BAR_TOKEN = (FIRST_WARN_BAR_TOKEN + NB_WARNING_TYPES - 1),
};
CCASSERT(NBGL_TOKENS, LAST_WARN_BAR_TOKEN + 1 < FIRST_USER_TOKEN);

typedef enum {
    REVIEW_NAV = 0,
    SETTINGS_NAV,
    GENERIC_NAV,
    STREAMING_NAV
} NavType_t;

typedef struct DetailsContext_s {
    uint8_t     nbPages;
    uint8_t     currentPage;
    bool        wrapping;
    const char *tag;
    const char *value;
    const char *nextPageStart;
} DetailsContext_t;

typedef struct AddressConfirmationContext_s {
    nbgl_layoutTagValue_t tagValuePairs[ADDR_VERIF_NB_PAIRS];
    nbgl_layout_t        *modalLayout;
    uint8_t               nbPairs;
} AddressConfirmationContext_t;

#ifdef NBGL_KEYPAD
typedef struct KeypadContext_s {
    uint8_t                 pinEntry[KEYPAD_MAX_DIGITS + 1];  // +1 for the NUL terminator
    uint8_t                 pinLen;
    uint8_t                 pinMinDigits;
    uint8_t                 pinMaxDigits;
    nbgl_layout_t          *layoutCtx;
    bool                    hidden;
    nbgl_pinValidCallback_t onValidatePin;
} KeypadContext_t;
#endif

#ifdef NBGL_KEYBOARD
typedef struct KeyboardContext_s {
    nbgl_layoutKeyboardContent_t   keyboardContent;
    char                          *entryBuffer;
    uint8_t                        entryMaxLen;
    int                            keyboardIndex;
    keyboardCase_t                 casing;
    nbgl_layout_t                 *layoutCtx;
    nbgl_keyboardButtonsCallback_t getSuggestionButtons;
} KeyboardContext_t;
#endif

typedef struct ReviewWithWarningContext_s {
    bool                              isStreaming;
    nbgl_operationType_t              operationType;
    const nbgl_contentTagValueList_t *tagValueList;
    const nbgl_icon_details_t        *icon;
    const char                       *reviewTitle;
    const char                       *reviewSubTitle;
    const char                       *finishTitle;
    const nbgl_warning_t             *warning;
    nbgl_choiceCallback_t             choiceCallback;
    nbgl_layout_t                    *layoutCtx;
    nbgl_layout_t                    *modalLayout;
    uint8_t                           securityReportLevel;  // level 1 is the first level of menus
    bool                              isIntro;  // set to true during intro (before actual review)
} ReviewWithWarningContext_t;

typedef struct ChoiceWithDetailsContext_s {
    const nbgl_genericDetails_t *details;
    nbgl_layout_t               *layoutCtx;
    nbgl_layout_t               *modalLayout;
    uint8_t                      level;  // level 1 is the first level of menus
} ChoiceWithDetailsContext_t;

typedef enum {
    SHARE_CTX_KEYPAD,
    SHARE_CTX_REVIEW_WITH_WARNING,
    SHARE_CTX_CHOICE_WITH_DETAILS,
} SharedContextUsage_t;

// this union is intended to save RAM for context storage
// indeed, these 3 contexts cannot happen simultaneously
typedef struct {
    union {
#ifdef NBGL_KEYPAD
        KeypadContext_t keypad;
#endif
#ifdef NBGL_KEYBOARD
        KeyboardContext_t keyboard;
#endif
        ReviewWithWarningContext_t reviewWithWarning;
        ChoiceWithDetailsContext_t choiceWithDetails;
    };
    SharedContextUsage_t usage;
} SharedContext_t;

typedef enum {
    USE_CASE_GENERIC = 0,
    USE_CASE_SPINNER,
    USE_CASE_IDLE  // Home page (or empty page with NBGL_NO_HOME): Info & Settings can be shown
} GenericContextType_t;

typedef struct {
    GenericContextType_t   type;  // type of Generic context usage
    uint8_t                spinnerPosition;
    nbgl_genericContents_t genericContents;
    int8_t                 currentContentIdx;
    uint8_t                currentContentElementNb;
    uint8_t                currentElementIdx;
    bool                   hasStartingContent;
    bool                   hasFinishingContent;
    const char            *detailsItem;
    const char            *detailsvalue;
    bool                   detailsWrapping;
    bool                   validWarningCtx;  // set to true if the WarningContext is valid
    const nbgl_contentTagValue_t
        *currentPairs;  // to be used to retrieve the pairs with value alias
    nbgl_contentTagValueCallback_t
                  currentCallback;    // to be used to retrieve the pairs with value alias
    uint8_t       currentNbPairs;     // total number of pairs in currentPairs (or currentCallback)
    uint8_t       currentStartIndex;  // index of the first pair to get with currentCallback
    nbgl_layout_t modalLayout;
    nbgl_layout_t backgroundLayout;
    const nbgl_contentInfoList_t     *currentInfos;
    const nbgl_contentTagValueList_t *currentTagValues;
    // unsliced infos list of the current generic page, to retrieve the extension of a touched
    // info (copied, because the content may come from a temporary buffer)
    nbgl_contentInfoList_t currentPageInfos;
    nbgl_tipBox_t          tipBox;
    SharedContext_t        sharedCtx;  // multi-purpose context shared for non-concurrent usages
} GenericContext_t;

typedef struct {
    const char                   *appName;
    const nbgl_icon_details_t    *appIcon;
    const char                   *tagline;
    const nbgl_genericContents_t *settingContents;
    const nbgl_contentInfoList_t *infosList;
    nbgl_homeAction_t             homeAction;
    nbgl_callback_t               quitCallback;
} nbgl_homeAndSettingsContext_t;

typedef struct {
    nbgl_operationType_t  operationType;
    nbgl_choiceCallback_t choiceCallback;
} nbgl_reviewContext_t;

typedef struct {
    nbgl_operationType_t       operationType;
    nbgl_choiceCallback_t      choiceCallback;
    nbgl_callback_t            skipCallback;
    const nbgl_icon_details_t *icon;
    uint8_t                    stepPageNb;
} nbgl_reviewStreamingContext_t;

typedef union {
    nbgl_homeAndSettingsContext_t homeAndSettings;
    nbgl_reviewContext_t          review;
    nbgl_reviewStreamingContext_t reviewStreaming;
} nbgl_BundleNavContext_t;

typedef struct {
    const nbgl_icon_details_t *icon;
    const char                *text;
    const char                *subText;
} SecurityReportItem_t;

/**********************
 *  STATIC VARIABLES
 **********************/

// char buffers to build some strings
static char tmpString[W3C_DESCRIPTION_MAX_LEN];

// multi-purposes callbacks
static nbgl_callback_t              onQuit;
static nbgl_callback_t              onContinue;
static nbgl_callback_t              onAction;
static nbgl_navCallback_t           onNav;
static nbgl_layoutTouchCallback_t   onControls;
static nbgl_contentActionCallback_t onContentAction;
static nbgl_choiceCallback_t        onChoice;
static nbgl_callback_t              onModalConfirm;

// contexts for background and modal pages
static nbgl_page_t *pageContext;
static nbgl_page_t *modalPageContext;

// context for pages
static const char *pageTitle;

// context for tip-box
#define activeTipBox genericContext.tipBox

// context for navigation use case
static nbgl_pageNavigationInfo_t navInfo;
static NavType_t                 navType;

static DetailsContext_t detailsContext;

// context for address review
static AddressConfirmationContext_t addressConfirmationContext;

// contexts for generic navigation
static GenericContext_t genericContext;
static nbgl_content_t
    localContentsList[3];  // 3 needed for nbgl_useCaseReview (starting page / tags / final page)
static uint8_t genericContextPagesInfo[MAX_PAGE_NB / PAGES_PER_UINT8];

// contexts for bundle navigation
static nbgl_BundleNavContext_t bundleNavContext;

// indexed by nbgl_contentType_t
static const uint8_t nbMaxElementsPerContentType[] = {
    1,  // CENTERED_INFO
    1,  // EXTENDED_CENTER
    1,  // INFO_LONG_PRESS
    1,  // INFO_BUTTON
    1,  // TAG_VALUE_LIST (computed dynamically)
    1,  // TAG_VALUE_DETAILS
    1,  // TAG_VALUE_CONFIRM
    3,  // SWITCHES_LIST (computed dynamically)
    3,  // INFOS_LIST (computed dynamically)
    5,  // CHOICES_LIST (computed dynamically)
    5,  // BARS_LIST (computed dynamically)
};

// clang-format off
static const SecurityReportItem_t securityReportItems[NB_WARNING_TYPES] = {
    [BLIND_SIGNING_WARN] = {
        .icon    = &WARNING_ICON,
        .text    = "Blind signing required",
        .subText = "This transaction's details are not fully verifiable. If "
                   "you sign, you could lose all your assets."
    },
    [W3C_ISSUE_WARN] = {
        .icon    = &WARNING_ICON,
        .text    = "Transaction Check unavailable",
        .subText = NULL
    },
    [W3C_RISK_DETECTED_WARN] = {
        .icon    = &WARNING_ICON,
        .text    = "Risk detected",
        .subText = "This transaction was scanned as risky by Web3 Checks."
    },
    [W3C_THREAT_DETECTED_WARN] = {
        .icon    = &WARNING_ICON,
        .text    = "Critical threat",
        .subText = "This transaction was scanned as malicious by Web3 Checks."
    },
    [W3C_NO_THREAT_WARN] = {
        .icon    = NULL,
        .text    = "No threat detected",
        .subText = "Transaction Check didn't find any threat, but always "
                    "review transaction details carefully."
    }
};
// clang-format on

// configuration of warning when using @ref nbgl_useCaseReviewBlindSigning()
static const nbgl_warning_t blindSigningWarning = {.predefinedSet = (1 << BLIND_SIGNING_WARN)};

// local copy of a caller's warning, used when it has to be normalized (see normalizeWarning())
static nbgl_warning_t normalizedWarning;

#ifdef NBGL_QRCODE
/* buffer to store reduced address under QR Code */
static char reducedAddress[QRCODE_REDUCED_ADDR_LEN];
#endif  // NBGL_QRCODE

/**********************
 *  STATIC FUNCTIONS
 **********************/
static void displayReviewPage(uint8_t page, bool forceFullRefresh);
static void displayDetailsPage(uint8_t page, bool forceFullRefresh);
static void displayTagValueListModalPage(uint8_t pageIdx, bool forceFullRefresh);
static void displayFullValuePage(const char                   *backText,
                                 const char                   *aliasText,
                                 const nbgl_contentValueExt_t *extension);
static void displayInfosListModal(const char                   *modalTitle,
                                  const nbgl_contentInfoList_t *infos,
                                  bool                          fromReview);
static void displayTagValueListModal(const nbgl_contentTagValueList_t *tagValues);
static void displaySettingsPage(uint8_t page, bool forceFullRefresh);
static void displayGenericContextPage(uint8_t pageIdx, bool forceFullRefresh);
static void pageCallback(int token, uint8_t index);

static uint8_t getNbInfosInPage(uint8_t                       nbInfos,
                                const nbgl_contentInfoList_t *infosList,
                                uint8_t                       startIndex,
                                bool                          withNav);
static uint8_t getNbSwitchesInPage(uint8_t                           nbSwitches,
                                   const nbgl_contentSwitchesList_t *switchesList,
                                   uint8_t                           startIndex,
                                   bool                              withNav);
static uint8_t getNbBarsInPage(uint8_t                       nbBars,
                               const nbgl_contentBarsList_t *barsList,
                               uint8_t                       startIndex,
                               bool                          withNav);
#ifdef NBGL_QRCODE
static void displayAddressQRCode(void);
#endif  // NBGL_QRCODE

static uint8_t  getNbLinesInDetailsPage(const nbgl_contentTagValue_t *pair);
static bool     isPairFittingInDetailsPage(const nbgl_contentTagValue_t *pair, bool wrapping);
static uint16_t getNbDetailsPages(const char *value, bool wrapping);
static uint8_t  getNbTagValuesInDetailsPage(uint8_t                           nbPairs,
                                            const nbgl_contentTagValueList_t *tagValueList,
                                            uint8_t                           startIndex);

static void modalLayoutTouchCallback(int token, uint8_t index);
static void displaySkipWarning(void);

#ifdef NBGL_NO_HOME
static void bundleNavStartIdle(void);
#else   // NBGL_NO_HOME
static void bundleNavStartHome(void);
static void bundleNavStartSettings(void);
#endif  // NBGL_NO_HOME
static void bundleNavStartSettingsAtPage(uint8_t initSettingPage);

static void           bundleNavReviewStreamingChoice(bool confirm);
static nbgl_layout_t *displayModalDetails(const nbgl_warningDetails_t *details, uint8_t token);
static void           displaySecurityReport(uint32_t set);
static void           displayCustomizedSecurityReport(const nbgl_warningDetails_t *details);
static void           displayInitialWarning(void);
static void           useCaseReview(nbgl_operationType_t              operationType,
                                    const nbgl_contentTagValueList_t *tagValueList,
                                    const nbgl_icon_details_t        *icon,
                                    const char                       *reviewTitle,
                                    const char                       *reviewSubTitle,
                                    const char                       *finishTitle,
                                    const nbgl_tipBox_t              *tipBox,
                                    nbgl_choiceCallback_t             choiceCallback,
                                    bool                              isLight,
                                    bool                              playNotifSound);
static void           useCaseReviewStreamingStart(nbgl_operationType_t       operationType,
                                                  const nbgl_icon_details_t *icon,
                                                  const char                *reviewTitle,
                                                  const char                *reviewSubTitle,
                                                  nbgl_choiceCallback_t      choiceCallback,
                                                  bool                       playNotifSound);
static void           useCaseHomeExt(const char                *appName,
                                     const nbgl_icon_details_t *appIcon,
                                     const char                *tagline,
                                     bool                       withSettings,
                                     nbgl_homeAction_t         *homeAction,
                                     nbgl_callback_t            topRightCallback,
                                     nbgl_callback_t            quitCallback);
static void           displayDetails(const char *tag, const char *value, bool wrapping);

static void reset_callbacks_and_context(void)
{
    onQuit          = NULL;
    onContinue      = NULL;
    onAction        = NULL;
    onNav           = NULL;
    onControls      = NULL;
    onContentAction = NULL;
    onChoice        = NULL;
    memset(&genericContext, 0, sizeof(genericContext));
}

// Helper to set genericContext page info
static void genericContextSetPageInfo(uint8_t pageIdx, uint8_t nbElements, bool flag)
{
    uint8_t pageData = SET_PAGE_NB_ELEMENTS(nbElements) + SET_PAGE_FLAG(flag);

    genericContextPagesInfo[pageIdx / PAGES_PER_UINT8]
        &= ~(0x0F << ((pageIdx % PAGES_PER_UINT8) * PAGE_DATA_BITS));
    genericContextPagesInfo[pageIdx / PAGES_PER_UINT8]
        |= pageData << ((pageIdx % PAGES_PER_UINT8) * PAGE_DATA_BITS);
}

// Helper to get genericContext page info
static void genericContextGetPageInfo(uint8_t pageIdx, uint8_t *nbElements, bool *flag)
{
    uint8_t pageData = genericContextPagesInfo[pageIdx / PAGES_PER_UINT8]
                       >> ((pageIdx % PAGES_PER_UINT8) * PAGE_DATA_BITS);
    if (nbElements != NULL) {
        *nbElements = GET_PAGE_NB_ELEMENTS(pageData);
    }
    if (flag != NULL) {
        *flag = GET_PAGE_FLAG(pageData);
    }
}

// Simple helper to get the number of elements inside a nbgl_content_t
static uint8_t getContentNbElement(const nbgl_content_t *content)
{
    switch (content->type) {
        case TAG_VALUE_LIST:
            return content->content.tagValueList.nbPairs;
        case TAG_VALUE_CONFIRM:
            return content->content.tagValueConfirm.tagValueList.nbPairs;
        case SWITCHES_LIST:
            return content->content.switchesList.nbSwitches;
        case INFOS_LIST:
            return content->content.infosList.nbInfos;
        case CHOICES_LIST:
            return content->content.choicesList.nbChoices;
        case BARS_LIST:
            return content->content.barsList.nbBars;
        default:
            return 1;
    }
}

// Helper to retrieve the pair at the given index in a tag/value list, either from the pairs array
// or using the callback. The index is relative to the first pair of the list, so with a callback,
// the startIndex of the list is added to it
static const nbgl_contentTagValue_t *getTagValuePair(const nbgl_contentTagValueList_t *tagValueList,
                                                     uint8_t                           index)
{
    static nbgl_contentTagValue_t emptyPair;
    const nbgl_contentTagValue_t *pair;

    if (tagValueList->pairs != NULL) {
        return PIC(&tagValueList->pairs[index]);
    }
    pair = PIC(tagValueList->callback(tagValueList->startIndex + index));
    if (pair == NULL) {
        // an empty pair is used if the callback doesn't provide one
        LOG_WARN(USE_CASE_LOGGER, "getTagValuePair(): no pair for index %d\n", index);
        memset(&emptyPair, 0, sizeof(emptyPair));
        emptyPair.item  = "";
        emptyPair.value = "";
        pair            = &emptyPair;
    }
    return pair;
}

// Callback given to the layer drawing the current page, to retrieve its pairs from the application
// callback, with the same empty pair fallback
static nbgl_contentTagValue_t *getCurrentPageTagValuePair(uint8_t pairIndex)
{
    nbgl_contentTagValueList_t tagValueList = {0};

    tagValueList.callback = genericContext.currentCallback;
    return (nbgl_contentTagValue_t *) getTagValuePair(&tagValueList, pairIndex);
}

// Callback given to the layer drawing a modal page of a TAG_VALUE_LIST_ALIAS alias, to retrieve
// its pairs from the callback of the alias list, with the same empty pair fallback.
// (genericContext.currentCallback can't be used, it is the one of the review page behind the modal)
static nbgl_contentTagValue_t *getModalTagValuePair(uint8_t pairIndex)
{
    nbgl_contentTagValueList_t tagValueList = {0};

    tagValueList.callback = genericContext.currentTagValues->callback;
    return (nbgl_contentTagValue_t *) getTagValuePair(&tagValueList, pairIndex);
}

// Computes the index of the first pair (relative to the list) of the given page of the alias
// tag/value list modal, and the number of pairs in this page, by replaying the pagination from the
// first page. No page table is used, so that the number of pages is not bounded (at most one page
// per pair, see getNbTagValuesInDetailsPage()), and so that the number of pairs per page is not
// limited by the encoding of a page table
static uint8_t getTagValueListModalPage(const nbgl_contentTagValueList_t *tagValues,
                                        uint8_t                           pageIdx,
                                        uint8_t                          *nbPairsInPage)
{
    uint8_t startIdx = 0;
    uint8_t page     = 0;

    *nbPairsInPage = 0;
    while (startIdx < tagValues->nbPairs) {
        uint8_t nbPairs
            = getNbTagValuesInDetailsPage(tagValues->nbPairs - startIdx, tagValues, startIdx);
        if (page == pageIdx) {
            *nbPairsInPage = nbPairs;
            break;
        }
        startIdx += nbPairs;
        page++;
    }
    return startIdx;
}

static bool checkTagValueList(const nbgl_contentTagValueList_t *tagValueList, bool checkDetails);

// Helper to check that the value of a pair of a review list can be displayed in full in the "More"
// details modal, used when the pair is too long to fit in a review page: this modal has at most
// UINT8_MAX pages (its navigation is on uint8_t), so the end of a value needing more pages would
// never be reachable before approving the review (see displayDetails()).
// A centered info pair has no "More" button, so its value is not checked.
static bool isDetailsValueDisplayable(const nbgl_contentTagValue_t *pair, bool wrapping)
{
    if (pair->centeredInfo || (pair->value == NULL)) {
        return true;
    }
    return getNbDetailsPages(pair->value, wrapping) <= UINT8_MAX;
}

// Helper to check that the details of a pair displayed as an alias can be displayed in full:
// the list of an INFO_LIST_ALIAS or TAG_VALUE_LIST_ALIAS alias must exist and must not be empty
// (its modal would have no page), and the one of a TAG_VALUE_LIST_ALIAS alias using a callback
// must be provided with all its pairs by it. Otherwise touching the alias would crash, or display
// empty details, or nothing at all, preventing to verify the actual value.
// Moreover, every pair of a TAG_VALUE_LIST_ALIAS alias must fit alone in a page of its modal: the
// modal has no continuation page for a value, so the end of a longer value would be truncated and
// never displayed (only a max number of lines explicitly set on the pair by the application is
// allowed to shorten it).
// (pairs of an alias list are not checked for aliases, since their details are not reachable)
static bool isAliasDetailsValid(const nbgl_contentTagValue_t *pair)
{
    const nbgl_contentValueExt_t *extension;

    // the extension is in an union with valueIcon, only relevant for an alias
    if (!pair->aliasValue || (pair->extension == NULL)) {
        return true;
    }
    extension = PIC(pair->extension);
    if (extension->aliasType == INFO_LIST_ALIAS) {
        const nbgl_contentInfoList_t *infoList = PIC(extension->infolist);
        return (infoList != NULL) && (infoList->nbInfos > 0);
    }
    if (extension->aliasType == TAG_VALUE_LIST_ALIAS) {
        const nbgl_contentTagValueList_t *aliasList = PIC(extension->tagValuelist);
        if ((aliasList == NULL) || (aliasList->nbPairs == 0)
            || !checkTagValueList(aliasList, false)) {
            return false;
        }
        for (uint8_t i = 0; i < aliasList->nbPairs; i++) {
            // the modal is always drawn without wrapping (see displayTagValueListModal(), which
            // resets detailsContext)
            if (!isPairFittingInDetailsPage(getTagValuePair(aliasList, i), false)) {
                return false;
            }
        }
    }
    return true;
}

// Helper to check that all pairs of a non NULL tag/value list retrieved with a callback are
// provided by it, with an index fitting in uint8_t (from startIndex to startIndex + nbPairs - 1).
// If checkDetails is true, the details of every pair displayed as an alias are checked too
// (see isAliasDetailsValid()), as well as the "More" details of every pair (see
// isDetailsValueDisplayable()).
// An empty list is valid, since no pair is retrieved from it.
static bool checkTagValueList(const nbgl_contentTagValueList_t *tagValueList, bool checkDetails)
{
    if (tagValueList->nbPairs == 0) {
        return true;
    }
    if (tagValueList->pairs == NULL) {
        if ((tagValueList->callback == NULL)
            || (((uint16_t) tagValueList->startIndex + tagValueList->nbPairs) > (UINT8_MAX + 1))) {
            return false;
        }
    }
    else if (!checkDetails) {
        return true;
    }
    for (uint8_t i = 0; i < tagValueList->nbPairs; i++) {
        const nbgl_contentTagValue_t *pair;

        if (tagValueList->pairs != NULL) {
            pair = PIC(&tagValueList->pairs[i]);
        }
        else {
            pair = PIC(tagValueList->callback(tagValueList->startIndex + i));
        }
        // the "More" details of the pair are checked BEFORE its alias details: checking the
        // latter invokes the callback of the alias list, which may overwrite the storage of
        // this pair (a callback is allowed to return a reusable static pair)
        if ((pair == NULL)
            || (checkDetails
                && (!isDetailsValueDisplayable(pair, tagValueList->wrapping)
                    || !isAliasDetailsValid(pair)))) {
            return false;
        }
    }
    return true;
}

// Helper to check that all pairs of a tag/value list retrieved with a callback are provided by it,
// with an index fitting in uint8_t (from startIndex to startIndex + nbPairs - 1), and that the
// details of all its aliases and the "More" details of all its pairs can be displayed in full.
// A NULL list is valid: callers where the list is mandatory must reject it themselves.
// An empty list is valid too, since no pair is retrieved from it.
static bool isTagValueListValid(const nbgl_contentTagValueList_t *tagValueList)
{
    return (tagValueList == NULL) || checkTagValueList(tagValueList, true);
}

// Helper to check that the whole address to verify can be displayed in the ADDR_VERIF_NB_PAIRS
// pages of the address confirmation, otherwise a suffix of the address would never be displayed
// before the "Confirm" action. A null number of pages is also rejected, in case of overflow.
static bool isAddressReviewable(const char *address)
{
    if (address == NULL) {
        return false;
    }
    uint8_t nbChunks = nbgl_getTextNbPagesInWidth(
        LARGE_MEDIUM_FONT, address, NB_MAX_LINES_IN_REVIEW, AVAILABLE_WIDTH);
    return (nbChunks > 0) && (nbChunks <= ADDR_VERIF_NB_PAIRS);
}

// Helper to retrieve the content inside a nbgl_genericContents_t using
// either the contentsList or using the contentGetterCallback
static const nbgl_content_t *getContentAtIdx(const nbgl_genericContents_t *genericContents,
                                             int8_t                        contentIdx,
                                             nbgl_content_t               *content)
{
    if (contentIdx < 0 || contentIdx >= genericContents->nbContents) {
        LOG_DEBUG(USE_CASE_LOGGER, "No content available at %d\n", contentIdx);
        return NULL;
    }

    if (genericContents->callbackCallNeeded) {
        // Retrieve content through callback, but first memset the content.
        memset(content, 0, sizeof(nbgl_content_t));
        genericContents->contentGetterCallback(contentIdx, content);
        return content;
    }
    else {
        // Retrieve content through list
        return PIC(&genericContents->contentsList[contentIdx]);
    }
}

// Helper to check that all tag/value lists in a nbgl_genericContents_t are valid and not empty
// (an empty list would give a page without content, preventing to go further in the review)
static bool isGenericContentsValid(const nbgl_genericContents_t *genericContents)
{
    nbgl_content_t                    content = {0};
    const nbgl_content_t             *p_content;
    const nbgl_contentTagValueList_t *tagValueList;

    for (int i = 0; i < genericContents->nbContents; i++) {
        p_content = getContentAtIdx(genericContents, i, &content);
        if (p_content == NULL) {
            return false;
        }
        if (p_content->type == TAG_VALUE_LIST) {
            tagValueList = &p_content->content.tagValueList;
        }
        else if (p_content->type == TAG_VALUE_CONFIRM) {
            tagValueList = &p_content->content.tagValueConfirm.tagValueList;
        }
        else {
            continue;
        }
        if ((tagValueList->nbPairs == 0) || !isTagValueListValid(tagValueList)) {
            return false;
        }
    }
    return true;
}

static void prepareNavInfo(bool isReview, uint8_t nbPages, const char *rejectText)
{
    memset(&navInfo, 0, sizeof(navInfo));

    navInfo.nbPages           = nbPages;
    navInfo.tuneId            = TUNE_TAP_CASUAL;
    navInfo.progressIndicator = false;
    navInfo.navType           = NAV_WITH_BUTTONS;

    if (isReview == false) {
        navInfo.navWithButtons.navToken   = NAV_TOKEN;
        navInfo.navWithButtons.backButton = true;
    }
    else {
        navInfo.quitToken               = REJECT_TOKEN;
        navInfo.navWithButtons.quitText = rejectText;
        navInfo.navWithButtons.navToken = NAV_TOKEN;
        navInfo.navWithButtons.backButton
            = ((navType == STREAMING_NAV) && (nbPages < 2)) ? false : true;
        navInfo.navWithButtons.visiblePageIndicator = (navType != STREAMING_NAV);
    }
}

static void prepareReviewFirstPage(nbgl_contentCenter_t      *contentCenter,
                                   const nbgl_icon_details_t *icon,
                                   const char                *reviewTitle,
                                   const char                *reviewSubTitle)
{
    contentCenter->icon        = icon;
    contentCenter->title       = reviewTitle;
    contentCenter->description = reviewSubTitle;
    contentCenter->subText     = "Swipe to review";
    contentCenter->smallTitle  = NULL;
    contentCenter->iconHug     = 0;
    contentCenter->padding     = false;
    contentCenter->illustrType = ICON_ILLUSTRATION;
}

static const char *getFinishTitle(nbgl_operationType_t operationType, const char *finishTitle)
{
    if (finishTitle != NULL) {
        return finishTitle;
    }
    switch (operationType & REAL_TYPE_MASK) {
        case TYPE_TRANSACTION:
            return "Sign transaction";
        case TYPE_MESSAGE:
            return "Sign message";
        default:
            return "Sign operation";
    }
}

static void prepareReviewLastPage(nbgl_operationType_t         operationType,
                                  nbgl_contentInfoLongPress_t *infoLongPress,
                                  const nbgl_icon_details_t   *icon,
                                  const char                  *finishTitle)
{
    infoLongPress->text           = getFinishTitle(operationType, finishTitle);
    infoLongPress->icon           = icon;
    infoLongPress->longPressText  = "Hold to sign";
    infoLongPress->longPressToken = CONFIRM_TOKEN;
}

static void prepareReviewLightLastPage(nbgl_operationType_t       operationType,
                                       nbgl_contentInfoButton_t  *infoButton,
                                       const nbgl_icon_details_t *icon,
                                       const char                *finishTitle)
{
    infoButton->text = getFinishTitle(operationType, finishTitle);
    infoButton->icon = icon;
    if (operationType & ADDRESS_BOOK_OPERATION) {
        infoButton->buttonText = "Confirm";
    }
    else {
        infoButton->buttonText = "Approve";
    }
    infoButton->buttonToken = CONFIRM_TOKEN;
}

static const char *getRejectReviewText(nbgl_operationType_t operationType)
{
    if (operationType & ADDRESS_BOOK_OPERATION) {
        return "Cancel";
    }
    return "Reject";
}

// function called when navigating (or exiting) modal details pages
// or when skip choice is displayed
static void pageModalCallback(int token, uint8_t index)
{
    LOG_DEBUG(USE_CASE_LOGGER, "pageModalCallback, token = %d, index = %d\n", token, index);

    if (token == INFOS_TIP_BOX_TOKEN) {
        // the icon next to info type alias has been touched
        displayFullValuePage(activeTipBox.infos.infoTypes[index],
                             activeTipBox.infos.infoContents[index],
                             &activeTipBox.infos.infoExtensions[index]);
        return;
    }
    else if (token == INFO_ALIAS_TOKEN) {
        // the icon next to info type alias has been touched, but coming from review
        displayFullValuePage(genericContext.currentInfos->infoTypes[index],
                             genericContext.currentInfos->infoContents[index],
                             &genericContext.currentInfos->infoExtensions[index]);
        return;
    }
    nbgl_pageRelease(modalPageContext);
    modalPageContext = NULL;
    if (token == NAV_TOKEN) {
        if (index == EXIT_PAGE) {
            // redraw the background layer
            nbgl_screenRedraw();
            nbgl_refresh();
        }
        else {
            displayDetailsPage(index, false);
        }
    }
    if (token == MODAL_NAV_TOKEN) {
        if (index == EXIT_PAGE) {
            // redraw the background layer
            nbgl_screenRedraw();
            nbgl_refresh();
        }
        else {
            displayTagValueListModalPage(index, false);
        }
    }
    else if (token == QUIT_TOKEN) {
        // redraw the background layer
        nbgl_screenRedraw();
        nbgl_refresh();
    }
    else if (token == QUIT_TIPBOX_MODAL_TOKEN) {
        // if in "warning context", go back to security report
        if (reviewWithWarnCtx.securityReportLevel == 2) {
            reviewWithWarnCtx.securityReportLevel = 1;
            displaySecurityReport(reviewWithWarnCtx.warning->predefinedSet);
        }
        else {
            // redraw the background layer
            nbgl_screenRedraw();
            nbgl_refresh();
        }
    }
    else if (token == SKIP_TOKEN) {
        if (index == 0) {
            // display the last forward only review page, whatever it is
            displayGenericContextPage(LAST_PAGE_FOR_REVIEW, true);
        }
        else {
            // display background, which should be the page where skip has been touched
            nbgl_screenRedraw();
            nbgl_refresh();
        }
    }
    else if (token == CHOICE_TOKEN) {
        if (index == 0) {
            if (onModalConfirm != NULL) {
                onModalConfirm();
                onModalConfirm = NULL;
            }
        }
        else {
            // display background, which should be the page where skip has been touched
            nbgl_screenRedraw();
            nbgl_refresh();
        }
    }
}

// generic callback for all pages except modal
static void pageCallback(int token, uint8_t index)
{
    LOG_DEBUG(USE_CASE_LOGGER, "pageCallback, token = %d, index = %d\n", token, index);
    if (token == QUIT_TOKEN) {
        if (onQuit != NULL) {
            onQuit();
        }
    }
    else if (token == CONTINUE_TOKEN) {
        if (onContinue != NULL) {
            onContinue();
        }
    }
    else if (token == CHOICE_TOKEN) {
        if (onChoice != NULL) {
            onChoice((index == 0) ? true : false);
        }
    }
    else if (token == ACTION_BUTTON_TOKEN) {
        if ((index == 0) && (onAction != NULL)) {
            onAction();
        }
        else if ((index == 1) && (onQuit != NULL)) {
            onQuit();
        }
    }
#ifdef NBGL_QRCODE
    else if (token == ADDRESS_QRCODE_BUTTON_TOKEN) {
        displayAddressQRCode();
    }
#endif  // NBGL_QRCODE
    else if (token == CONFIRM_TOKEN) {
        if (onChoice != NULL) {
            onChoice(true);
        }
    }
    else if (token == REJECT_TOKEN) {
        if (onChoice != NULL) {
            onChoice(false);
        }
    }
    else if (token == DETAILS_BUTTON_TOKEN) {
        displayDetails(genericContext.detailsItem,
                       genericContext.detailsvalue,
                       genericContext.detailsWrapping);
    }
    else if (token == NAV_TOKEN) {
        if (index == EXIT_PAGE) {
            if (onQuit != NULL) {
                onQuit();
            }
        }
        else {
            if (navType == GENERIC_NAV || navType == STREAMING_NAV) {
                displayGenericContextPage(index, false);
            }
            else if (navType == REVIEW_NAV) {
                displayReviewPage(index, false);
            }
            else {
                displaySettingsPage(index, false);
            }
        }
    }
    else if (token == NEXT_TOKEN) {
        if (onNav != NULL) {
            displayReviewPage(navInfo.activePage + 1, false);
        }
        else {
            displayGenericContextPage(navInfo.activePage + 1, false);
        }
    }
    else if (token == BACK_TOKEN) {
        if (onNav != NULL) {
            displayReviewPage(navInfo.activePage - 1, true);
        }
        else {
            displayGenericContextPage(navInfo.activePage - 1, false);
        }
    }
    else if (token == SKIP_TOKEN) {
        // display a modal warning to confirm skip
        displaySkipWarning();
    }
    else if (token == VALUE_ALIAS_TOKEN) {
        // the icon next to value alias has been touched
        const nbgl_contentTagValue_t *pair = NULL;
        // currentPairs (or currentCallback) is the unsliced list, so the absolute index of the
        // touched pair is the index of the first pair of the page plus the index in the page
        uint16_t absoluteIdx = (uint16_t) genericContext.currentElementIdx + index;
        if (absoluteIdx < genericContext.currentNbPairs) {
            if (genericContext.currentPairs != NULL) {
                pair = &genericContext.currentPairs[absoluteIdx];
            }
            else if (genericContext.currentCallback != NULL) {
                pair = PIC(
                    genericContext.currentCallback(genericContext.currentStartIndex + absoluteIdx));
            }
        }
        if ((pair != NULL) && (pair->extension != NULL)) {
            displayFullValuePage(pair->item, pair->value, PIC(pair->extension));
        }
        else {
            LOG_WARN(USE_CASE_LOGGER, "pageCallback(): no alias for index %d\n", absoluteIdx);
        }
    }
    else if (token == INFO_ALIAS_TOKEN) {
        // the icon next to an info of a (possibly paginated) generic infos list has been
        // touched: currentPageInfos is the unsliced list, so use the absolute index
        const nbgl_contentInfoList_t *infos = &genericContext.currentPageInfos;
        uint16_t absoluteIdx                = (uint16_t) genericContext.currentElementIdx + index;
        if ((absoluteIdx < infos->nbInfos) && (infos->withExtensions)
            && (infos->infoExtensions != NULL)) {
            const nbgl_contentValueExt_t *extension = PIC(&infos->infoExtensions[absoluteIdx]);
            displayFullValuePage(PIC(((const char *const *) PIC(infos->infoTypes))[absoluteIdx]),
                                 PIC(((const char *const *) PIC(infos->infoContents))[absoluteIdx]),
                                 extension);
        }
        else {
            LOG_WARN(USE_CASE_LOGGER, "pageCallback(): no info alias for index %d\n", absoluteIdx);
        }
    }
    else if (token == BLIND_WARNING_TOKEN) {
        reviewWithWarnCtx.isIntro = false;
        reviewWithWarnCtx.warning = NULL;
        displaySecurityReport(1 << BLIND_SIGNING_WARN);
    }
    else if (token == WARNING_BUTTON_TOKEN) {
        // top-right button, display the security modal
        reviewWithWarnCtx.securityReportLevel = 1;
        // if preset is used
        if (reviewWithWarnCtx.warning->predefinedSet) {
            displaySecurityReport(reviewWithWarnCtx.warning->predefinedSet);
        }
        else {
            // use customized warning
            if (reviewWithWarnCtx.isIntro) {
                displayCustomizedSecurityReport(reviewWithWarnCtx.warning->introDetails);
            }
            else {
                displayCustomizedSecurityReport(reviewWithWarnCtx.warning->reviewDetails);
            }
        }
    }
    else if (token == TIP_BOX_TOKEN) {
        // if warning context is valid and if W3C directly display same as top-right
        if (genericContext.validWarningCtx && (reviewWithWarnCtx.warning->predefinedSet != 0)) {
            reviewWithWarnCtx.securityReportLevel = 1;
            displaySecurityReport(reviewWithWarnCtx.warning->predefinedSet);
        }
        else {
            displayInfosListModal(activeTipBox.modalTitle, &activeTipBox.infos, false);
        }
    }
    else {  // probably a control provided by caller
        if (onContentAction != NULL) {
            onContentAction(token, index, navInfo.activePage);
        }
        if (onControls != NULL) {
            onControls(token, index);
        }
    }
}

// callback used for confirmation
static void tickerCallback(void)
{
    nbgl_pageRelease(pageContext);
    if (onQuit != NULL) {
        onQuit();
    }
}

// function used to display the current page in review
static void displaySettingsPage(uint8_t page, bool forceFullRefresh)
{
    nbgl_pageContent_t content = {0};

    if (onNav == NULL) {
        LOG_WARN(USE_CASE_LOGGER, "displaySettingsPage(): onNav callback is NULL\n");
        return;
    }
    if (onNav(page, &content) == false) {
        return;
    }

    // override some fields
    content.title            = pageTitle;
    content.isTouchableTitle = true;
    content.titleToken       = QUIT_TOKEN;
    content.tuneId           = TUNE_TAP_CASUAL;

    navInfo.activePage = page;
    pageContext        = nbgl_pageDrawGenericContent(&pageCallback, &navInfo, &content);

    if (forceFullRefresh) {
        nbgl_refreshSpecial(FULL_COLOR_CLEAN_REFRESH);
    }
    else {
        nbgl_refreshSpecial(FULL_COLOR_PARTIAL_REFRESH);
    }
}

// function used to display the current page in review
static void displayReviewPage(uint8_t page, bool forceFullRefresh)
{
    nbgl_pageContent_t content = {0};

    // ensure the page is valid
    if ((navInfo.nbPages != 0) && (page >= (navInfo.nbPages))) {
        return;
    }
    navInfo.activePage = page;
    if (onNav == NULL) {
        LOG_WARN(USE_CASE_LOGGER, "displayReviewPage(): onNav callback is NULL\n");
        return;
    }
    if (onNav(navInfo.activePage, &content) == false) {
        return;
    }

    // override some fields
    content.title            = NULL;
    content.isTouchableTitle = false;
    content.tuneId           = TUNE_TAP_CASUAL;

    if (content.type == INFO_LONG_PRESS) {  // last page
        // for forward only review without known length...
        // if we don't do that we cannot remove the '>' in the navigation bar at the last page
        navInfo.nbPages                      = navInfo.activePage + 1;
        content.infoLongPress.longPressToken = CONFIRM_TOKEN;
    }

    // override smallCaseForValue for tag/value types to false
    if (content.type == TAG_VALUE_DETAILS) {
        content.tagValueDetails.tagValueList.smallCaseForValue = false;
        // the maximum displayable number of lines for value is NB_MAX_LINES_IN_REVIEW (without More
        // button)
        content.tagValueDetails.tagValueList.nbMaxLinesForValue = NB_MAX_LINES_IN_REVIEW;
        content.tagValueDetails.tagValueList.hideEndOfLastLine  = true;
    }
    else if (content.type == TAG_VALUE_LIST) {
        content.tagValueList.smallCaseForValue = false;
    }
    else if (content.type == TAG_VALUE_CONFIRM) {
        content.tagValueConfirm.tagValueList.smallCaseForValue = false;
        // use confirm token for black button
        content.tagValueConfirm.confirmationToken = CONFIRM_TOKEN;
    }

    pageContext = nbgl_pageDrawGenericContent(&pageCallback, &navInfo, &content);

    if (forceFullRefresh) {
        nbgl_refreshSpecial(FULL_COLOR_CLEAN_REFRESH);
    }
    else {
        nbgl_refreshSpecial(FULL_COLOR_PARTIAL_REFRESH);
    }
}

// Helper that does the computing of which nbgl_content_t and which element in the content should be
// displayed for the next generic context navigation page
static const nbgl_content_t *genericContextComputeNextPageParams(uint8_t         pageIdx,
                                                                 nbgl_content_t *content,
                                                                 uint8_t *p_nbElementsInNextPage,
                                                                 bool    *p_flag)
{
    int8_t  nextContentIdx = genericContext.currentContentIdx;
    int16_t nextElementIdx = genericContext.currentElementIdx;
    uint8_t nbElementsInNextPage;

    // Retrieve info on the next page
    genericContextGetPageInfo(pageIdx, &nbElementsInNextPage, p_flag);
    *p_nbElementsInNextPage = nbElementsInNextPage;

    // Handle forward navigation:
    // add to current index the number of pairs of the currently active page
    if (pageIdx > navInfo.activePage) {
        uint8_t nbElementsInCurrentPage;

        genericContextGetPageInfo(navInfo.activePage, &nbElementsInCurrentPage, NULL);
        nextElementIdx += nbElementsInCurrentPage;

        // Handle case where the content to be displayed is in the next content
        // In such case start at element index 0.
        // If currentContentElementNb == 0, means not initialized, so skip
        if ((nextElementIdx >= genericContext.currentContentElementNb)
            && (genericContext.currentContentElementNb > 0)) {
            nextContentIdx += 1;
            nextElementIdx = 0;
        }
    }

    // Handle backward navigation:
    // add to current index the number of pairs of the currently active page
    if (pageIdx < navInfo.activePage) {
        // Backward navigation: remove to current index the number of pairs of the current page
        nextElementIdx -= nbElementsInNextPage;

        // Handle case where the content to be displayed is in the previous content
        // In such case set a negative number as element index so that it is handled
        // later once the previous content is accessible so that its elements number
        // can be retrieved.
        if (nextElementIdx < 0) {
            nextContentIdx -= 1;
            nextElementIdx = -nbElementsInNextPage;
        }
    }

    const nbgl_content_t *p_content;
    // Retrieve next content
    if ((nextContentIdx == -1) && (genericContext.hasStartingContent)) {
        p_content = &STARTING_CONTENT;
    }
    else if ((nextContentIdx == genericContext.genericContents.nbContents)
             && (genericContext.hasFinishingContent)) {
        p_content = &FINISHING_CONTENT;
    }
    else {
        p_content = getContentAtIdx(&genericContext.genericContents, nextContentIdx, content);

        if (p_content == NULL) {
            LOG_DEBUG(USE_CASE_LOGGER, "Fail to retrieve content\n");
            return NULL;
        }
    }

    // Handle cases where we are going to display data from a new content:
    // - navigation to a previous or to the next content
    // - First page display (genericContext.currentContentElementNb == 0)
    //
    // In such case we need to:
    // - Update genericContext.currentContentIdx
    // - Update genericContext.currentContentElementNb
    // - Update onContentAction callback
    // - Update nextElementIdx in case it was previously not calculable
    if ((nextContentIdx != genericContext.currentContentIdx)
        || (genericContext.currentContentElementNb == 0)) {
        genericContext.currentContentIdx       = nextContentIdx;
        genericContext.currentContentElementNb = getContentNbElement(p_content);
        onContentAction                        = PIC(p_content->contentActionCallback);
        if (nextElementIdx < 0) {
            nextElementIdx = genericContext.currentContentElementNb + nextElementIdx;
        }
    }

    // Sanity check
    if ((nextElementIdx < 0) || (nextElementIdx >= genericContext.currentContentElementNb)) {
        LOG_DEBUG(USE_CASE_LOGGER,
                  "Invalid element index %d / %d\n",
                  nextElementIdx,
                  genericContext.currentContentElementNb);
        return NULL;
    }

    // Update genericContext elements
    genericContext.currentElementIdx = nextElementIdx;
    navInfo.activePage               = pageIdx;

    return p_content;
}

// Returns the nbMaxLinesForValue of a TAG_VALUE_DETAILS review page drawing the given pair, so that
// the pair and the "More" button fit in the page below its header (nbgl_page.c removes
// NB_LINES_FOR_DETAILS_BUTTON lines from it for the button)
static uint8_t getDetailsPageMaxLines(const nbgl_contentTagValue_t *pair)
{
    const uint16_t lineHeight = nbgl_getFontLineHeight(layoutGetTagValueFont(false));
    uint32_t       maxHeight  = TAG_VALUE_AREA_HEIGHT;
    // margin above the pair (larger below the separation line of a title header), tag, space
    // between tag and value, and the button
    uint32_t height = (pageTitle != NULL) ? INTER_TAG_VALUE_MARGIN : PRE_TAG_VALUE_MARGIN;
    height += nbgl_getTextHeightInWidth(SMALL_REGULAR_FONT, pair->item, AVAILABLE_WIDTH, true)
              + TAG_VALUE_INTERVALE + SMALL_BUTTON_HEIGHT + BUTTON_MARGIN_Y;
    // potential alias sub-name, under the value
    if ((pair->aliasValue) && (pair->extension != NULL) && (pair->extension->aliasSubName)) {
        height += TAG_VALUE_INTERVALE + nbgl_getFontLineHeight(SMALL_REGULAR_FONT);
    }
    if ((pageTitle != NULL) || (navInfo.skipText != NULL)) {
        maxHeight -= TOUCHABLE_HEADER_BAR_HEIGHT - SMALL_CENTERING_HEADER;
    }
    // at least one line of value
    uint32_t nbLines = (height < maxHeight) ? ((maxHeight - height) / lineHeight) : 0;
    nbLines          = MAX(nbLines, 1) + NB_LINES_FOR_DETAILS_BUTTON;
    return (uint8_t) MIN(nbLines, NB_MAX_LINES_IN_REVIEW);
}

// Helper that generates a nbgl_pageContent_t to be displayed for the next generic context
// navigation page
static bool genericContextPreparePageContent(const nbgl_content_t *p_content,
                                             uint8_t               nbElementsInPage,
                                             bool                  flag,
                                             nbgl_pageContent_t   *pageContent)
{
    uint8_t nextElementIdx = genericContext.currentElementIdx;

    pageContent->title            = pageTitle;
    pageContent->isTouchableTitle = false;
    pageContent->tuneId           = TUNE_TAP_CASUAL;
    // The back arrow in the title is the way out of pages without a quit button in the footer
    // (settings). A review already has its reject button in the footer, so no arrow there.
    pageContent->titleToken
        = (navInfo.navWithButtons.quitText != NULL) ? NBGL_INVALID_TOKEN : QUIT_TOKEN;

    pageContent->type = p_content->type;
    switch (pageContent->type) {
        case CENTERED_INFO:
            memcpy(&pageContent->centeredInfo,
                   &p_content->content.centeredInfo,
                   sizeof(pageContent->centeredInfo));
            break;
        case EXTENDED_CENTER:
            memcpy(&pageContent->extendedCenter,
                   &p_content->content.extendedCenter,
                   sizeof(pageContent->extendedCenter));
            break;
        case INFO_LONG_PRESS:
            memcpy(&pageContent->infoLongPress,
                   &p_content->content.infoLongPress,
                   sizeof(pageContent->infoLongPress));
            break;

        case INFO_BUTTON:
            memcpy(&pageContent->infoButton,
                   &p_content->content.infoButton,
                   sizeof(pageContent->infoButton));
            break;

        case TAG_VALUE_LIST: {
            nbgl_contentTagValueList_t *p_tagValueList = &pageContent->tagValueList;
            uint8_t                     nbMaxLines     = NB_MAX_LINES_IN_REVIEW;

            // memorize pairs (or callback) for usage when alias is used
            genericContext.currentPairs      = p_content->content.tagValueList.pairs;
            genericContext.currentCallback   = p_content->content.tagValueList.callback;
            genericContext.currentNbPairs    = p_content->content.tagValueList.nbPairs;
            genericContext.currentStartIndex = p_content->content.tagValueList.startIndex;

            if (flag) {
                // Flag can be set if the pair is too long to fit or because it needs
                // to be displayed as centered info.

                // First retrieve the pair
                const nbgl_layoutTagValue_t *pair
                    = getTagValuePair(&p_content->content.tagValueList, nextElementIdx);

                if (pair->centeredInfo) {
                    pageContent->type = EXTENDED_CENTER;
                    prepareReviewFirstPage(&pageContent->extendedCenter.contentCenter,
                                           pair->valueIcon,
                                           pair->item,
                                           pair->value);

                    // Skip population of nbgl_contentTagValueList_t structure
                    p_tagValueList = NULL;
                }
                else {
                    // if the pair is too long to fit, we use a TAG_VALUE_DETAILS content
                    pageContent->type                               = TAG_VALUE_DETAILS;
                    pageContent->tagValueDetails.detailsButtonText  = "More";
                    pageContent->tagValueDetails.detailsButtonIcon  = NULL;
                    pageContent->tagValueDetails.detailsButtonToken = DETAILS_BUTTON_TOKEN;

                    p_tagValueList = &pageContent->tagValueDetails.tagValueList;
                    nbMaxLines     = getDetailsPageMaxLines(pair);

                    // Backup pair info for easy data access upon click on button
                    genericContext.detailsItem     = pair->item;
                    genericContext.detailsvalue    = pair->value;
                    genericContext.detailsWrapping = p_content->content.tagValueList.wrapping;
                }
            }

            if (p_tagValueList != NULL) {
                p_tagValueList->nbPairs = nbElementsInPage;
                p_tagValueList->token   = p_content->content.tagValueList.token;
                if (p_content->content.tagValueList.pairs != NULL) {
                    p_tagValueList->pairs
                        = PIC(&p_content->content.tagValueList.pairs[nextElementIdx]);
                    // parse pairs to check if any contains an alias for value
                    for (uint8_t i = 0; i < nbElementsInPage; i++) {
                        if (p_tagValueList->pairs[i].aliasValue) {
                            p_tagValueList->token = VALUE_ALIAS_TOKEN;
                            break;
                        }
                    }
                }
                else {
                    p_tagValueList->pairs    = NULL;
                    p_tagValueList->callback = getCurrentPageTagValuePair;
                    p_tagValueList->startIndex
                        = p_content->content.tagValueList.startIndex + nextElementIdx;
                    // parse pairs to check if any contains an alias for value
                    for (uint8_t i = 0; i < nbElementsInPage; i++) {
                        const nbgl_layoutTagValue_t *pair
                            = getTagValuePair(&p_content->content.tagValueList, nextElementIdx + i);
                        if (pair->aliasValue) {
                            p_tagValueList->token = VALUE_ALIAS_TOKEN;
                            break;
                        }
                    }
                }
                // (smallCaseForValue is also forced to false in getNbPagesForContent())
                p_tagValueList->smallCaseForValue  = false;
                p_tagValueList->nbMaxLinesForValue = nbMaxLines;
                p_tagValueList->hideEndOfLastLine  = true;
                p_tagValueList->wrapping           = p_content->content.tagValueList.wrapping;
            }

            break;
        }
        case TAG_VALUE_CONFIRM: {
            nbgl_contentTagValueList_t   *p_tagValueList;
            bool                          isLastPage = ((nextElementIdx + nbElementsInPage)
                               == p_content->content.tagValueConfirm.tagValueList.nbPairs);
            const nbgl_contentTagValue_t *tallPair   = NULL;
            if (flag && !isLastPage) {
                tallPair = getTagValuePair(&p_content->content.tagValueConfirm.tagValueList,
                                           nextElementIdx);
            }
            // the last pair, alone because it doesn't fit with the buttons (see
            // getNbPagesForContent()), or a pair too tall for a page before the last one: draw it
            // as in a TAG_VALUE_LIST, so with "More" if it is too tall
            if ((nbElementsInPage == 0) || ((tallPair != NULL) && !tallPair->centeredInfo)) {
                nbgl_content_t pairContent       = {.type = TAG_VALUE_LIST};
                pairContent.content.tagValueList = p_content->content.tagValueConfirm.tagValueList;
                return genericContextPreparePageContent(&pairContent, 1, flag, pageContent);
            }
            // only display a TAG_VALUE_CONFIRM if we are at the last page
            if (isLastPage) {
                memcpy(&pageContent->tagValueConfirm,
                       &p_content->content.tagValueConfirm,
                       sizeof(pageContent->tagValueConfirm));
                p_tagValueList = &pageContent->tagValueConfirm.tagValueList;
            }
            else {
                // else display it as a TAG_VALUE_LIST: preserve list-level
                // settings (nbMaxLinesForValue, wrapping, smallCaseForValue,
                // hideEndOfLastLine, token...) so intermediate pages render
                // identically to the last page
                pageContent->type         = TAG_VALUE_LIST;
                pageContent->tagValueList = p_content->content.tagValueConfirm.tagValueList;
                p_tagValueList            = &pageContent->tagValueList;
            }
            // with the flag on the last page, only the buttons: the pair is drawn in the previous
            // page
            p_tagValueList->nbPairs = (flag && isLastPage) ? 0 : nbElementsInPage;
            if (p_content->content.tagValueConfirm.tagValueList.pairs != NULL) {
                p_tagValueList->pairs
                    = PIC(&p_content->content.tagValueConfirm.tagValueList.pairs[nextElementIdx]);
                // parse pairs to check if any contains an alias for value
                for (uint8_t i = 0; i < nbElementsInPage; i++) {
                    if (p_tagValueList->pairs[i].aliasValue) {
                        p_tagValueList->token = VALUE_ALIAS_TOKEN;
                        break;
                    }
                }
            }
            else {
                p_tagValueList->pairs    = NULL;
                p_tagValueList->callback = getCurrentPageTagValuePair;
                p_tagValueList->startIndex
                    = p_content->content.tagValueConfirm.tagValueList.startIndex + nextElementIdx;
                // parse pairs to check if any contains an alias for value
                for (uint8_t i = 0; i < nbElementsInPage; i++) {
                    const nbgl_layoutTagValue_t *pair = getTagValuePair(
                        &p_content->content.tagValueConfirm.tagValueList, nextElementIdx + i);
                    if ((pair != NULL) && (pair->aliasValue)) {
                        p_tagValueList->token = VALUE_ALIAS_TOKEN;
                        break;
                    }
                }
            }
            // memorize pairs (or callback) for usage when alias is used: the unsliced list must
            // be used, because the touched pair is retrieved with its absolute index
            genericContext.currentPairs
                = PIC(p_content->content.tagValueConfirm.tagValueList.pairs);
            genericContext.currentCallback
                = p_content->content.tagValueConfirm.tagValueList.callback;
            genericContext.currentNbPairs = p_content->content.tagValueConfirm.tagValueList.nbPairs;
            genericContext.currentStartIndex
                = p_content->content.tagValueConfirm.tagValueList.startIndex;
            break;
        }
        case SWITCHES_LIST:
            pageContent->switchesList.nbSwitches = nbElementsInPage;
            pageContent->switchesList.switches
                = PIC(&p_content->content.switchesList.switches[nextElementIdx]);
            break;
        case INFOS_LIST:
            pageContent->infosList.nbInfos = nbElementsInPage;
            pageContent->infosList.infoTypes
                = PIC(&p_content->content.infosList.infoTypes[nextElementIdx]);
            pageContent->infosList.infoContents
                = PIC(&p_content->content.infosList.infoContents[nextElementIdx]);
            // keep extensions (full values), sliced like the texts, so that they remain
            // inspectable when the list is paginated
            if ((p_content->content.infosList.withExtensions)
                && (p_content->content.infosList.infoExtensions != NULL)) {
                pageContent->infosList.withExtensions = true;
                pageContent->infosList.infoExtensions
                    = PIC(&p_content->content.infosList.infoExtensions[nextElementIdx]);
                pageContent->infosList.token = INFO_ALIAS_TOKEN;
                // memorize the unsliced list, the touched info is retrieved with its absolute
                // index
                genericContext.currentPageInfos = p_content->content.infosList;
            }
            break;
        case CHOICES_LIST:
            memcpy(&pageContent->choicesList,
                   &p_content->content.choicesList,
                   sizeof(pageContent->choicesList));
            pageContent->choicesList.nbChoices = nbElementsInPage;
            pageContent->choicesList.names
                = PIC(&p_content->content.choicesList.names[nextElementIdx]);
            if ((p_content->content.choicesList.initChoice >= nextElementIdx)
                && (p_content->content.choicesList.initChoice
                    < nextElementIdx + nbElementsInPage)) {
                pageContent->choicesList.initChoice
                    = p_content->content.choicesList.initChoice - nextElementIdx;
            }
            else {
                pageContent->choicesList.initChoice = nbElementsInPage;
            }
            break;
        case BARS_LIST:
            pageContent->barsList.nbBars = nbElementsInPage;
            pageContent->barsList.barTexts
                = PIC(&p_content->content.barsList.barTexts[nextElementIdx]);
            pageContent->barsList.tokens = PIC(&p_content->content.barsList.tokens[nextElementIdx]);
            pageContent->barsList.tuneId = p_content->content.barsList.tuneId;
            break;
        default:
            LOG_DEBUG(USE_CASE_LOGGER, "Unsupported type %d\n", pageContent->type);
            return false;
    }

    bool isFirstOrLastPage
        = ((p_content->type == CENTERED_INFO) || (p_content->type == EXTENDED_CENTER))
          || (p_content->type == INFO_LONG_PRESS);
    nbgl_operationType_t operationType
        = (navType == STREAMING_NAV)
              ? bundleNavContext.reviewStreaming.operationType
              : ((navType == GENERIC_NAV) ? bundleNavContext.review.operationType : 0);

    // if first or last page of review and blind/risky operation, add the warning top-right button
    if (isFirstOrLastPage
        && (operationType & (BLIND_OPERATION | RISKY_OPERATION | NO_THREAT_OPERATION))) {
        // if issue is only Web3Checks "no threat", use privacy icon
        if ((operationType & NO_THREAT_OPERATION)
            && !(reviewWithWarnCtx.warning->predefinedSet & (1 << BLIND_SIGNING_WARN))) {
            pageContent->topRightIcon = &PRIVACY_ICON;
        }
        else {
            pageContent->topRightIcon = &WARNING_ICON;
        }

        pageContent->topRightToken
            = (operationType & BLIND_OPERATION) ? BLIND_WARNING_TOKEN : WARNING_BUTTON_TOKEN;
    }
    // if first or last page of an advanced review with customized review details, add the
    // top-right button giving access to these details, with the caller provided icon
    else if (isFirstOrLastPage && ((navType == STREAMING_NAV) || (navType == GENERIC_NAV))
             && (sharedContext.usage == SHARE_CTX_REVIEW_WITH_WARNING)
             && (reviewWithWarnCtx.warning != NULL)
             && (reviewWithWarnCtx.warning->predefinedSet == 0)
             && (reviewWithWarnCtx.warning->reviewDetails != NULL)) {
        pageContent->topRightIcon  = (reviewWithWarnCtx.warning->reviewTopRightIcon != NULL)
                                         ? reviewWithWarnCtx.warning->reviewTopRightIcon
                                         : &WARNING_ICON;
        pageContent->topRightToken = WARNING_BUTTON_TOKEN;
    }

    return true;
}

// function used to display the current page in generic context navigation mode
static void displayGenericContextPage(uint8_t pageIdx, bool forceFullRefresh)
{
    // Retrieve next page parameters
    nbgl_content_t        content = {0};
    uint8_t               nbElementsInPage;
    bool                  flag;
    const nbgl_content_t *p_content = NULL;

    if (navType == STREAMING_NAV) {
        if (pageIdx == LAST_PAGE_FOR_REVIEW) {
            if (bundleNavContext.reviewStreaming.skipCallback != NULL) {
                bundleNavContext.reviewStreaming.skipCallback();
            }
            return;
        }
        else if (pageIdx >= bundleNavContext.reviewStreaming.stepPageNb) {
            bundleNavReviewStreamingChoice(true);
            return;
        }
    }
    else {
        // if coming from Skip modal, let's say we are at the last page
        if (pageIdx == LAST_PAGE_FOR_REVIEW) {
            pageIdx = navInfo.nbPages - 1;
        }
    }

    if (navInfo.activePage == pageIdx) {
        p_content
            = genericContextComputeNextPageParams(pageIdx, &content, &nbElementsInPage, &flag);
    }
    else if (navInfo.activePage < pageIdx) {
        // Support going more than one step forward.
        // It occurs when initializing a navigation on an arbitrary page
        for (int i = navInfo.activePage + 1; i <= pageIdx; i++) {
            p_content = genericContextComputeNextPageParams(i, &content, &nbElementsInPage, &flag);
        }
    }
    else {
        if (pageIdx - navInfo.activePage > 1) {
            // We don't support going more than one step backward as it doesn't occurs for now?
            LOG_DEBUG(USE_CASE_LOGGER, "Unsupported navigation\n");
            return;
        }
        p_content
            = genericContextComputeNextPageParams(pageIdx, &content, &nbElementsInPage, &flag);
    }

    if (p_content == NULL) {
        return;
    }
    // if the operation is skippable
    if ((navType != STREAMING_NAV)
        && (bundleNavContext.review.operationType & SKIPPABLE_OPERATION)) {
        // only present the "Skip" header on actual tag/value pages
        if ((pageIdx > 0) && (pageIdx < (navInfo.nbPages - 1))) {
            navInfo.progressIndicator = false;
            navInfo.skipText          = "Skip";
            navInfo.skipToken         = SKIP_TOKEN;
        }
        else {
            navInfo.skipText = NULL;
        }
    }

    // Create next page content
    nbgl_pageContent_t pageContent = {0};
    if (!genericContextPreparePageContent(p_content, nbElementsInPage, flag, &pageContent)) {
        return;
    }

    pageContext = nbgl_pageDrawGenericContent(&pageCallback, &navInfo, &pageContent);

    if (forceFullRefresh) {
        nbgl_refreshSpecial(FULL_COLOR_CLEAN_REFRESH);
    }
    else {
        nbgl_refreshSpecial(FULL_COLOR_PARTIAL_REFRESH);
    }
}

// from the given position in the value of the current details context, return the number of bytes
// to skip to start the next details page, or 0 if all the remaining text fits in the page. Used to
// count, display and go back to the pages, so that they always match.
// If not NULL, ellipsis is set to true if the page ends with "..." (replacing its last 3 chars,
// which are displayed again at the beginning of the next page)
static uint16_t getDetailsPageLen(const char *text, bool wrapping, bool *ellipsis)
{
    uint16_t len;

    if (ellipsis != NULL) {
        *ellipsis = false;
    }
    if (nbgl_getTextNbLinesInWidth(SMALL_BOLD_FONT, text, AVAILABLE_WIDTH, wrapping)
        <= NB_MAX_LINES_IN_DETAILS) {
        return 0;
    }
    nbgl_getTextMaxLenInNbLines(
        SMALL_BOLD_FONT, text, AVAILABLE_WIDTH, NB_MAX_LINES_IN_DETAILS, &len, wrapping);
    // don't start next page on a \n
    if (text[len] == '\n') {
        len++;
    }
    else if (!wrapping) {
        len -= 3;
        if (ellipsis != NULL) {
            *ellipsis = true;
        }
    }
    return len;
}

// returns the number of pages needed to display the given value in the "More" details modal, with
// exactly the same split as the one used to display them. The count stops as soon as it exceeds
// UINT8_MAX, the max number of pages of the modal: such a value can't be displayed in full, and is
// rejected when starting the review (see isDetailsValueDisplayable())
static uint16_t getNbDetailsPages(const char *value, bool wrapping)
{
    uint16_t nbPages = 1;
    uint16_t len;

    while ((nbPages <= UINT8_MAX) && ((len = getDetailsPageLen(value, wrapping, NULL)) > 0)) {
        value += len;
        nbPages++;
    }
    return nbPages;
}

// from the current details context, return a pointer on the details at the given page
static const char *getDetailsPageAt(uint8_t detailsPage)
{
    uint8_t     page        = 0;
    const char *currentChar = detailsContext.value;
    while (page < detailsPage) {
        currentChar = currentChar + getDetailsPageLen(currentChar, detailsContext.wrapping, NULL);
        page++;
    }
    return currentChar;
}

// function used to display the current page in details review mode
static void displayDetailsPage(uint8_t detailsPage, bool forceFullRefresh)
{
    static nbgl_layoutTagValue_t currentPair;
    nbgl_pageNavigationInfo_t    info    = {.activePage                = detailsPage,
                                            .nbPages                   = detailsContext.nbPages,
                                            .navType                   = NAV_WITH_BUTTONS,
                                            .quitToken                 = QUIT_TOKEN,
                                            .navWithButtons.navToken   = NAV_TOKEN,
                                            .navWithButtons.quitButton = true,
                                            .navWithButtons.backButton = true,
                                            .navWithButtons.quitText   = NULL,
                                            .progressIndicator         = false,
                                            .tuneId                    = TUNE_TAP_CASUAL};
    nbgl_pageContent_t           content = {.type                           = TAG_VALUE_LIST,
                                            .topRightIcon                   = NULL,
                                            .tagValueList.nbPairs           = 1,
                                            .tagValueList.pairs             = &currentPair,
                                            .tagValueList.smallCaseForValue = true,
                                            .tagValueList.wrapping = detailsContext.wrapping};

    if (modalPageContext != NULL) {
        nbgl_pageRelease(modalPageContext);
    }
    currentPair.item = detailsContext.tag;
    // if move backward or first page
    if (detailsPage <= detailsContext.currentPage) {
        // recompute current start from beginning
        currentPair.value = getDetailsPageAt(detailsPage);
        forceFullRefresh  = true;
    }
    // else move forward
    else {
        currentPair.value = detailsContext.nextPageStart;
    }
    detailsContext.currentPage = detailsPage;
    bool     ellipsis;
    uint16_t len = getDetailsPageLen(currentPair.value, detailsContext.wrapping, &ellipsis);

    if (len > 0) {
        content.tagValueDetails.tagValueList.hideEndOfLastLine = ellipsis;
        // memorize next position to save processing
        detailsContext.nextPageStart = currentPair.value + len;
        // use special feature to keep only NB_MAX_LINES_IN_DETAILS lines and replace the last 3
        // chars by "...", only if the next char to display in next page is not '\n'
        content.tagValueList.nbMaxLinesForValue = NB_MAX_LINES_IN_DETAILS;
    }
    else {
        detailsContext.nextPageStart            = NULL;
        content.tagValueList.nbMaxLinesForValue = 0;
    }
    if (info.nbPages == 1) {
        // if only one page, no navigation bar, and use a footer instead
        info.navWithButtons.quitText = "Close";
    }
    modalPageContext = nbgl_pageDrawGenericContentExt(&pageModalCallback, &info, &content, true);

    if (forceFullRefresh) {
        nbgl_refreshSpecial(FULL_COLOR_CLEAN_REFRESH);
    }
    else {
        nbgl_refreshSpecial(FULL_COLOR_PARTIAL_REFRESH);
    }
}

// function used to display the content of a full value, when touching an alias of a tag/value pair
static void displayFullValuePage(const char                   *backText,
                                 const char                   *aliasText,
                                 const nbgl_contentValueExt_t *extension)
{
    const char *modalTitle
        = (extension->backText != NULL) ? PIC(extension->backText) : PIC(backText);
    if (extension->aliasType == INFO_LIST_ALIAS) {
        // such a list is rejected when starting the review (see isAliasDetailsValid()), but
        // nothing must be drawn from it anyway
        if ((extension->infolist == NULL) || (extension->infolist->nbInfos == 0)) {
            LOG_WARN(USE_CASE_LOGGER, "displayFullValuePage(): no info list to display\n");
            return;
        }
        genericContext.currentInfos = extension->infolist;
        displayInfosListModal(modalTitle, extension->infolist, true);
    }
    else if (extension->aliasType == TAG_VALUE_LIST_ALIAS) {
        genericContext.currentTagValues = extension->tagValuelist;
        displayTagValueListModal(extension->tagValuelist);
    }
    else {
        nbgl_layoutDescription_t layoutDescription = {.modal            = true,
                                                      .withLeftBorder   = true,
                                                      .onActionCallback = &modalLayoutTouchCallback,
                                                      .tapActionText    = NULL};
        nbgl_layoutHeader_t      headerDesc        = {.type               = HEADER_BACK_AND_TEXT,
                                                      .separationLine     = false,
                                                      .backAndText.token  = 0,
                                                      .backAndText.tuneId = TUNE_TAP_CASUAL,
                                                      .backAndText.text   = modalTitle};
        genericContext.modalLayout                 = nbgl_layoutGet(&layoutDescription);
        // add header with the tag part of the pair, to go back
        nbgl_layoutAddHeader(genericContext.modalLayout, &headerDesc);
        // add either QR Code or full value text
        if (extension->aliasType == QR_CODE_ALIAS) {
#ifdef NBGL_QRCODE
            nbgl_layoutQRCode_t qrCode
                = {.url      = extension->fullValue,
                   .text1    = (extension->title != NULL) ? extension->title : extension->fullValue,
                   .text2    = extension->explanation,
                   .centered = true,
                   .offsetY  = 0};

            nbgl_layoutAddQRCode(genericContext.modalLayout, &qrCode);
#endif  // NBGL_QRCODE
        }
        else {
            nbgl_layoutTextContent_t content = {0};
            content.title                    = aliasText;
            if (extension->aliasType == ENS_ALIAS) {
                content.info = "ENS names are resolved by Ledger backend.";
            }
            else if (extension->aliasType == ADDRESS_BOOK_ALIAS) {
                if (extension->aliasSubName != NULL) {
                    content.descriptions[content.nbDescriptions] = extension->aliasSubName;
                    content.nbDescriptions++;
                }
            }
            else {
                content.info = extension->explanation;
            }
            // add full value text
            content.descriptions[content.nbDescriptions] = extension->fullValue;
            content.nbDescriptions++;
            // add trusted name if present (combined Address Book+Trusted Name case)
            if ((extension->aliasType == ADDRESS_BOOK_ALIAS) && (extension->explanation != NULL)) {
                content.descriptions[content.nbDescriptions] = extension->explanation;
                content.nbDescriptions++;
            }
            nbgl_layoutAddTextContent(genericContext.modalLayout, &content);
        }
        // draw & refresh
        nbgl_layoutDraw(genericContext.modalLayout);
        nbgl_refresh();
    }
}

// function used to display the modal containing tip-box infos
static void displayInfosListModal(const char                   *modalTitle,
                                  const nbgl_contentInfoList_t *infos,
                                  bool                          fromReview)
{
    nbgl_pageNavigationInfo_t info = {.activePage                = 0,
                                      .nbPages                   = 1,
                                      .navType                   = NAV_WITH_BUTTONS,
                                      .quitToken                 = QUIT_TIPBOX_MODAL_TOKEN,
                                      .navWithButtons.navToken   = NAV_TOKEN,
                                      .navWithButtons.quitButton = false,
                                      .navWithButtons.backButton = true,
                                      .navWithButtons.quitText   = NULL,
                                      .progressIndicator         = false,
                                      .tuneId                    = TUNE_TAP_CASUAL};
    nbgl_pageContent_t        content
        = {.type                     = INFOS_LIST,
           .topRightIcon             = NULL,
           .infosList.nbInfos        = infos->nbInfos,
           .infosList.withExtensions = infos->withExtensions,
           .infosList.infoTypes      = infos->infoTypes,
           .infosList.infoContents   = infos->infoContents,
           .infosList.infoExtensions = infos->infoExtensions,
           .infosList.token          = fromReview ? INFO_ALIAS_TOKEN : INFOS_TIP_BOX_TOKEN,
           .title                    = modalTitle,
           .titleToken               = QUIT_TIPBOX_MODAL_TOKEN,
           .tuneId                   = TUNE_TAP_CASUAL};

    if (modalPageContext != NULL) {
        nbgl_pageRelease(modalPageContext);
    }
    modalPageContext = nbgl_pageDrawGenericContentExt(&pageModalCallback, &info, &content, true);

    nbgl_refreshSpecial(FULL_COLOR_CLEAN_REFRESH);
}

// function used to display the modal containing alias tag-value pairs
static void displayTagValueListModalPage(uint8_t pageIdx, bool forceFullRefresh)
{
    nbgl_pageNavigationInfo_t info    = {.activePage                = pageIdx,
                                         .nbPages                   = detailsContext.nbPages,
                                         .navType                   = NAV_WITH_BUTTONS,
                                         .quitToken                 = QUIT_TOKEN,
                                         .navWithButtons.navToken   = MODAL_NAV_TOKEN,
                                         .navWithButtons.quitButton = true,
                                         .navWithButtons.backButton = true,
                                         .navWithButtons.quitText   = NULL,
                                         .progressIndicator         = false,
                                         .tuneId                    = TUNE_TAP_CASUAL};
    nbgl_pageContent_t        content = {.type                           = TAG_VALUE_LIST,
                                         .topRightIcon                   = NULL,
                                         .tagValueList.smallCaseForValue = true,
                                         .tagValueList.wrapping          = detailsContext.wrapping};
    uint8_t                   nbElementsInPage;
    uint8_t                   firstPairIdx;

    firstPairIdx
        = getTagValueListModalPage(genericContext.currentTagValues, pageIdx, &nbElementsInPage);
    detailsContext.currentPage = pageIdx;

    content.tagValueList.nbPairs = nbElementsInPage;
    if (genericContext.currentTagValues->pairs != NULL) {
        content.tagValueList.pairs = &genericContext.currentTagValues->pairs[firstPairIdx];
    }
    else {
        // index of the pairs of the page is relative to the startIndex of the list
        content.tagValueList.callback = getModalTagValuePair;
        content.tagValueList.startIndex
            = genericContext.currentTagValues->startIndex + firstPairIdx;
    }
    if (nbElementsInPage == 1) {
        // a pair alone in its page may be too long to fit (see getNbTagValuesInDetailsPage()):
        // its value is then truncated to the lines fitting in the page, ending with "..."
        // Such a pair is rejected when starting the review (see isAliasDetailsValid()), so this
        // truncation is only a safety net
        content.tagValueList.nbMaxLinesForValue = getNbLinesInDetailsPage(
            getTagValuePair(genericContext.currentTagValues, firstPairIdx));
        content.tagValueList.hideEndOfLastLine = true;
    }
    if (info.nbPages == 1) {
        // if only one page, no navigation bar, and use a footer instead
        info.navWithButtons.quitText = "Close";
    }

    if (modalPageContext != NULL) {
        nbgl_pageRelease(modalPageContext);
    }
    modalPageContext = nbgl_pageDrawGenericContentExt(&pageModalCallback, &info, &content, true);

    if (forceFullRefresh) {
        nbgl_refreshSpecial(FULL_COLOR_CLEAN_REFRESH);
    }
    else {
        nbgl_refreshSpecial(FULL_COLOR_PARTIAL_REFRESH);
    }
}

#ifdef NBGL_QRCODE
static void displayAddressQRCode(void)
{
    // display the address as QR Code
    nbgl_layoutDescription_t layoutDescription = {.modal            = true,
                                                  .withLeftBorder   = true,
                                                  .onActionCallback = &modalLayoutTouchCallback,
                                                  .tapActionText    = NULL};
    nbgl_layoutHeader_t      headerDesc        = {
                    .type = HEADER_EMPTY, .separationLine = false, .emptySpace.height = SMALL_CENTERING_HEADER};
    nbgl_layoutQRCode_t qrCode = {.url      = addressConfirmationContext.tagValuePairs[0].value,
                                  .text1    = NULL,
                                  .centered = true,
                                  .offsetY  = 0};

    addressConfirmationContext.modalLayout = nbgl_layoutGet(&layoutDescription);
    // add empty header for better look
    nbgl_layoutAddHeader(addressConfirmationContext.modalLayout, &headerDesc);
    // compute nb lines to check whether it shall be shorten (max is 3 lines)
    uint16_t nbLines = nbgl_getTextNbLinesInWidth(SMALL_REGULAR_FONT,
                                                  addressConfirmationContext.tagValuePairs[0].value,
                                                  AVAILABLE_WIDTH,
                                                  false);

    if (nbLines <= QRCODE_NB_MAX_LINES) {
        qrCode.text2 = addressConfirmationContext.tagValuePairs[0].value;  // in gray
    }
    else {
        // only keep beginning and end of text, and add ... in the middle
        nbgl_textReduceOnNbLines(SMALL_REGULAR_FONT,
                                 addressConfirmationContext.tagValuePairs[0].value,
                                 AVAILABLE_WIDTH,
                                 QRCODE_NB_MAX_LINES,
                                 reducedAddress,
                                 QRCODE_REDUCED_ADDR_LEN);
        qrCode.text2 = reducedAddress;  // in gray
    }

    nbgl_layoutAddQRCode(addressConfirmationContext.modalLayout, &qrCode);

    nbgl_layoutAddFooter(
        addressConfirmationContext.modalLayout, "Close", DISMISS_QR_TOKEN, TUNE_TAP_CASUAL);
    nbgl_layoutDraw(addressConfirmationContext.modalLayout);
    nbgl_refresh();
}

#endif  // NBGL_QRCODE

// called when header is touched on modal page, to dismiss it
static void modalLayoutTouchCallback(int token, uint8_t index)
{
    UNUSED(index);
    if (token == DISMISS_QR_TOKEN) {
        // dismiss modal
        nbgl_layoutRelease(addressConfirmationContext.modalLayout);
        addressConfirmationContext.modalLayout = NULL;
        nbgl_screenRedraw();
    }
    else if (token == DISMISS_WARNING_TOKEN) {
        // dismiss modal
        nbgl_layoutRelease(reviewWithWarnCtx.modalLayout);
        // if already at first level, simply redraw the background
        if (reviewWithWarnCtx.securityReportLevel <= 1) {
            reviewWithWarnCtx.modalLayout = NULL;
            nbgl_screenRedraw();
        }
        else {
            // We are at level 2 of warning modal, so re-display the level 1
            reviewWithWarnCtx.securityReportLevel = 1;
            // if preset is used
            if (reviewWithWarnCtx.warning->predefinedSet) {
                displaySecurityReport(reviewWithWarnCtx.warning->predefinedSet);
            }
            else {
                // use customized warning
                const nbgl_warningDetails_t *details
                    = (reviewWithWarnCtx.isIntro) ? reviewWithWarnCtx.warning->introDetails
                                                  : reviewWithWarnCtx.warning->reviewDetails;
                displayCustomizedSecurityReport(details);
            }
            return;
        }
    }
    else if (token == DISMISS_DETAILS_TOKEN) {
        // dismiss modal
        nbgl_layoutRelease(choiceWithDetailsCtx.modalLayout);
        // if already at first level, simply redraw the background
        if (choiceWithDetailsCtx.level <= 1) {
            choiceWithDetailsCtx.modalLayout = NULL;
            nbgl_screenRedraw();
        }
        else {
            // We are at level 2 of details modal, so re-display the level 1
            choiceWithDetailsCtx.level = 1;
            choiceWithDetailsCtx.modalLayout
                = displayModalDetails(choiceWithDetailsCtx.details, DISMISS_DETAILS_TOKEN);
        }
    }
    else if ((token >= FIRST_WARN_BAR_TOKEN) && (token <= LAST_WARN_BAR_TOKEN)) {
        if (sharedContext.usage == SHARE_CTX_REVIEW_WITH_WARNING) {
            // dismiss modal before creating a new one
            nbgl_layoutRelease(reviewWithWarnCtx.modalLayout);
            reviewWithWarnCtx.securityReportLevel = 2;
            // if preset is used
            if (reviewWithWarnCtx.warning->predefinedSet) {
                displaySecurityReport(1 << (token - FIRST_WARN_BAR_TOKEN));
            }
            else {
                // use customized warning
                const nbgl_warningDetails_t *details
                    = (reviewWithWarnCtx.isIntro) ? reviewWithWarnCtx.warning->introDetails
                                                  : reviewWithWarnCtx.warning->reviewDetails;
                if (details->type == BAR_LIST_WARNING) {
                    displayCustomizedSecurityReport(
                        &details->barList.details[token - FIRST_WARN_BAR_TOKEN]);
                }
            }
        }
        else if ((sharedContext.usage == SHARE_CTX_CHOICE_WITH_DETAILS)
                 && (choiceWithDetailsCtx.details->barList.details != NULL)) {
            const nbgl_warningDetails_t *details
                = &choiceWithDetailsCtx.details->barList.details[token - FIRST_WARN_BAR_TOKEN];
            if (details->type != NO_TYPE_WARNING) {
                // dismiss modal before creating a new one
                nbgl_layoutRelease(choiceWithDetailsCtx.modalLayout);
                choiceWithDetailsCtx.level = 2;
                choiceWithDetailsCtx.modalLayout
                    = displayModalDetails(details, DISMISS_DETAILS_TOKEN);
            }
        }
        return;
    }
    else {
        // dismiss modal
        nbgl_layoutRelease(genericContext.modalLayout);
        genericContext.modalLayout = NULL;
        nbgl_screenRedraw();
    }
    nbgl_refresh();
}

// called when item are touched in layout
static void layoutTouchCallback(int token, uint8_t index)
{
    // choice buttons in initial warning page
    if (token == WARNING_CHOICE_TOKEN) {
        if (index == 0) {  // top button to exit
            reviewWithWarnCtx.choiceCallback(false);
        }
        else {  // bottom button to continue to review
            reviewWithWarnCtx.isIntro = false;
            if (reviewWithWarnCtx.isStreaming) {
                useCaseReviewStreamingStart(reviewWithWarnCtx.operationType,
                                            reviewWithWarnCtx.icon,
                                            reviewWithWarnCtx.reviewTitle,
                                            reviewWithWarnCtx.reviewSubTitle,
                                            reviewWithWarnCtx.choiceCallback,
                                            false);
            }
            else {
                useCaseReview(reviewWithWarnCtx.operationType,
                              reviewWithWarnCtx.tagValueList,
                              reviewWithWarnCtx.icon,
                              reviewWithWarnCtx.reviewTitle,
                              reviewWithWarnCtx.reviewSubTitle,
                              reviewWithWarnCtx.finishTitle,
                              &activeTipBox,
                              reviewWithWarnCtx.choiceCallback,
                              false,
                              false);
            }
        }
    }
    // top-right button in initial warning page
    else if (token == WARNING_BUTTON_TOKEN) {
        // start directly at first level of security report
        reviewWithWarnCtx.securityReportLevel = 1;
        // if preset is used
        if (reviewWithWarnCtx.warning->predefinedSet) {
            displaySecurityReport(reviewWithWarnCtx.warning->predefinedSet);
        }
        else {
            // use customized warning
            const nbgl_warningDetails_t *details = (reviewWithWarnCtx.isIntro)
                                                       ? reviewWithWarnCtx.warning->introDetails
                                                       : reviewWithWarnCtx.warning->reviewDetails;
            displayCustomizedSecurityReport(details);
        }
    }
    // top-right button in choice with details page
    else if (token == CHOICE_DETAILS_TOKEN) {
        choiceWithDetailsCtx.level = 1;
        choiceWithDetailsCtx.modalLayout
            = displayModalDetails(choiceWithDetailsCtx.details, DISMISS_DETAILS_TOKEN);
    }
    // main prelude page
    else if (token == PRELUDE_CHOICE_TOKEN) {
        if (index == 0) {  // top button to display details about prelude
            displayCustomizedSecurityReport(reviewWithWarnCtx.warning->prelude->details);
        }
        else {  // footer to continue to review
            if (HAS_INITIAL_WARNING(reviewWithWarnCtx.warning)) {
                displayInitialWarning();
            }
            else {
                reviewWithWarnCtx.isIntro = false;
                if (reviewWithWarnCtx.isStreaming) {
                    useCaseReviewStreamingStart(reviewWithWarnCtx.operationType,
                                                reviewWithWarnCtx.icon,
                                                reviewWithWarnCtx.reviewTitle,
                                                reviewWithWarnCtx.reviewSubTitle,
                                                reviewWithWarnCtx.choiceCallback,
                                                false);
                }
                else {
                    useCaseReview(reviewWithWarnCtx.operationType,
                                  reviewWithWarnCtx.tagValueList,
                                  reviewWithWarnCtx.icon,
                                  reviewWithWarnCtx.reviewTitle,
                                  reviewWithWarnCtx.reviewSubTitle,
                                  reviewWithWarnCtx.finishTitle,
                                  &activeTipBox,
                                  reviewWithWarnCtx.choiceCallback,
                                  false,
                                  false);
                }
            }
        }
    }
    // choice buttons
    else if (token == CHOICE_TOKEN) {
        if (onChoice != NULL) {
            onChoice((index == 0) ? true : false);
        }
    }
}

// called when skip button is touched in footer, during forward only review
static void displaySkipWarning(void)
{
    nbgl_pageConfirmationDescription_t info = {
        .cancelText         = "Go back to review",
        .centeredInfo.text1 = "Skip review?",
        .centeredInfo.text2
        = "If you're sure you don't need to review all fields, you can skip straight to signing.",
        .centeredInfo.text3   = NULL,
        .centeredInfo.style   = LARGE_CASE_INFO,
        .centeredInfo.icon    = &IMPORTANT_CIRCLE_ICON,
        .centeredInfo.offsetY = 0,
        .confirmationText     = "Yes, skip",
        .confirmationToken    = SKIP_TOKEN,
        .cancelToken          = SKIP_TOKEN,
        .tuneId               = TUNE_TAP_CASUAL,
        .modal                = true};
    if (modalPageContext != NULL) {
        nbgl_pageRelease(modalPageContext);
    }
    modalPageContext = nbgl_pageDrawConfirmation(&pageModalCallback, &info);
    nbgl_refreshSpecial(FULL_COLOR_PARTIAL_REFRESH);
}

#ifdef NBGL_KEYPAD
// called to update the keypad and automatically show / hide:
// - backspace key if no digits are present
// - validation key if the min digit is reached
// - keypad if the max number of digit is reached
static void updateKeyPad(bool add)
{
    bool                enableValidate, enableBackspace, enableDigits;
    bool                redrawKeypad = false;
    nbgl_refresh_mode_t mode         = BLACK_AND_WHITE_FAST_REFRESH;

    enableDigits    = (keypadContext.pinLen < keypadContext.pinMaxDigits);
    enableValidate  = (keypadContext.pinLen >= keypadContext.pinMinDigits);
    enableBackspace = (keypadContext.pinLen > 0);
    if (add) {
        if ((keypadContext.pinLen == keypadContext.pinMinDigits)
            ||  // activate "validate" button on keypad
            (keypadContext.pinLen == keypadContext.pinMaxDigits)
            ||                              // deactivate "digits" on keypad
            (keypadContext.pinLen == 1)) {  // activate "backspace"
            redrawKeypad = true;
        }
    }
    else {                                  // remove
        if ((keypadContext.pinLen == 0) ||  // deactivate "backspace" button on keypad
            (keypadContext.pinLen == (keypadContext.pinMinDigits - 1))
            ||  // deactivate "validate" button on keypad
            (keypadContext.pinLen
             == (keypadContext.pinMaxDigits - 1))) {  // reactivate "digits" on keypad
            redrawKeypad = true;
        }
    }
    if (keypadContext.hidden == true) {
        nbgl_layoutUpdateKeypadContent(keypadContext.layoutCtx, true, keypadContext.pinLen, NULL);
    }
    else {
        nbgl_layoutUpdateKeypadContent(
            keypadContext.layoutCtx, false, 0, (const char *) keypadContext.pinEntry);
    }
    if (redrawKeypad) {
        nbgl_layoutUpdateKeypad(
            keypadContext.layoutCtx, 0, enableValidate, enableBackspace, enableDigits);
    }

    if ((!add) && (keypadContext.pinLen == 0)) {
        // Full refresh to fully clean the bullets when reaching 0 digits
        mode = FULL_COLOR_REFRESH;
    }
    nbgl_refreshSpecialWithPostRefresh(mode, POST_REFRESH_FORCE_POWER_ON);
}

// called when a key is touched on the keypad
static void keypadCallback(char touchedKey)
{
    switch (touchedKey) {
        case BACKSPACE_KEY:
            if (keypadContext.pinLen > 0) {
                keypadContext.pinLen--;
                keypadContext.pinEntry[keypadContext.pinLen] = 0;
            }
            updateKeyPad(false);
            break;

        case VALIDATE_KEY:
            // Gray out keyboard / buttons as a first user feedback
            nbgl_layoutUpdateKeypad(keypadContext.layoutCtx, 0, false, false, true);
            nbgl_refreshSpecialWithPostRefresh(BLACK_AND_WHITE_FAST_REFRESH,
                                               POST_REFRESH_FORCE_POWER_ON);

            keypadContext.onValidatePin(keypadContext.pinEntry, keypadContext.pinLen);
            break;

        default:
            if ((touchedKey >= 0x30) && (touchedKey < 0x40)) {
                if (keypadContext.pinLen < keypadContext.pinMaxDigits) {
                    keypadContext.pinEntry[keypadContext.pinLen] = touchedKey;
                    keypadContext.pinLen++;
                }
                updateKeyPad(true);
            }
            break;
    }
}

static void keypadGeneric_cb(int token, uint8_t index)
{
    UNUSED(index);
    if (token != BACK_TOKEN) {
        return;
    }
    onQuit();
}
#endif

#ifdef NBGL_KEYBOARD
// called when a key is touched on the keyboard
static void keyboardCallback(char touchedKey)
{
    uint32_t mask    = 0;
    size_t   textLen = strlen(keyboardContext.entryBuffer);
    if (touchedKey == BACKSPACE_KEY) {
        if (textLen == 0) {
            // No action
            return;
        }
        keyboardContext.entryBuffer[--textLen] = '\0';
    }
    else {
        if (textLen >= keyboardContext.entryMaxLen) {
            // entry length can't be greater, so we mask every characters
            mask = -1;
        }
        else {
            keyboardContext.entryBuffer[textLen]   = touchedKey;
            keyboardContext.entryBuffer[++textLen] = '\0';
        }
    }
    if (keyboardContext.keyboardContent.type == KEYBOARD_WITH_SUGGESTIONS) {
        // if suggestions are displayed, we update them at each key press
        keyboardContext.getSuggestionButtons(&keyboardContext.keyboardContent, &mask);
    }
    if (textLen >= keyboardContext.entryMaxLen) {
        // entry length can't be greater, so whatever the suggestions, we mask every characters
        mask = -1;
    }
    nbgl_layoutUpdateKeyboardContent(keyboardContext.layoutCtx, &keyboardContext.keyboardContent);
    nbgl_layoutUpdateKeyboard(keyboardContext.layoutCtx,
                              keyboardContext.keyboardIndex,
                              mask,
                              false,
                              keyboardContext.casing);
    nbgl_refreshSpecialWithPostRefresh(BLACK_AND_WHITE_REFRESH, POST_REFRESH_FORCE_POWER_ON);
}

static void keyboardGeneric_cb(int token, uint8_t index)
{
    UNUSED(index);
    switch (token) {
        case BACK_TOKEN:
            onQuit();
            break;
        case KEYBOARD_CROSS_TOKEN:
            // Simulate a word of a single letter 'a' and trigger the backspace action
            keyboardContext.entryBuffer[0] = 'a';
            keyboardContext.entryBuffer[1] = '\0';
            keyboardCallback(BACKSPACE_KEY);
            break;
        case KEYBOARD_BUTTON_TOKEN:
            if (keyboardContext.keyboardContent.type == KEYBOARD_WITH_BUTTON) {
                onAction();
            }
            break;
        default:
            // only forward tokens matching a currently used suggestion button
            if ((keyboardContext.keyboardContent.type == KEYBOARD_WITH_SUGGESTIONS)
                && (token >= keyboardContext.keyboardContent.suggestionButtons.firstButtonToken)
                && (token < (keyboardContext.keyboardContent.suggestionButtons.firstButtonToken
                             + keyboardContext.keyboardContent.suggestionButtons.nbUsedButtons))) {
                onControls(token, index);
            }
            break;
    }
}
#endif

/**
 * @brief computes the height of the given tag/value pair, as drawn by nbgl_layoutAddTagValueList()
 *
 * @param pair tag/value pair
 * @param valueFont font used to draw the value
 * @param listMaxLines max number of lines of the values of the list (0 if not limited)
 * @param wrapping if true, the value is wrapped on separators like spaces
 * @param nbLines (output) number of lines of the value, as drawn
 * @return the height of the pair (tag, value and potential alias sub-name), in pixels
 */
static uint16_t getTagValueHeight(const nbgl_contentTagValue_t *pair,
                                  nbgl_font_id_e                valueFont,
                                  uint8_t                       listMaxLines,
                                  bool                          wrapping,
                                  uint16_t                     *nbLines)
{
    // computed in 32 bits and saturated at the end, so that a very long value (whose height
    // exceeds UINT16_MAX) can't wrap to a small height and be considered as fitting
    uint32_t height;
    uint8_t  maxLines = layoutGetTagValueMaxLines(listMaxLines, pair, NULL);

    // tag height (the tag is always wrapped), and space between tag and value
    height = (uint32_t) nbgl_getTextHeightInWidth(
                 SMALL_REGULAR_FONT, pair->item, AVAILABLE_WIDTH, true)
             + TAG_VALUE_INTERVALE;
    // value height, in a width reduced if there is an icon on its right, possibly limited to
    // maxLines lines
    *nbLines = nbgl_getTextNbLinesInWidth(
        valueFont, pair->value, layoutGetTagValueWidth(layoutGetTagValueIcon(pair)), wrapping);
    if ((maxLines > 0) && (*nbLines > maxLines)) {
        *nbLines = maxLines;
    }
    height += (uint32_t) *nbLines * nbgl_getFontLineHeight(valueFont);
    // potential alias sub-name, under the value
    if ((pair->aliasValue) && (pair->extension != NULL) && (pair->extension->aliasSubName)) {
        height += TAG_VALUE_INTERVALE + nbgl_getFontLineHeight(SMALL_REGULAR_FONT);
    }
    return (height > UINT16_MAX) ? UINT16_MAX : (uint16_t) height;
}

/**
 * @brief computes the number of tag/values pairs displayable in a page, with the given list of
 * tag/value pairs
 *
 * @param nbPairs number of tag/value pairs to use in \b tagValueList
 * @param tagValueList list of tag/value pairs
 * @param startIndex first index to consider in \b tagValueList (relative to the startIndex of
 *        \b tagValueList when its pairs are retrieved with its callback)
 * @param isSkippable if true, a skip header is added
 * @param withTitle if true, a title header is added
 * @param hasConfirmationButton if true, a confirmation button is added at last page
 * @param hasDetailsButton if true, a details button is added
 * @param requireSpecificDisplay (output) set to true if the tag/value needs a specific display:
 *        - centeredInfo flag is enabled
 *        - the tag/value doesn't fit in a page
 * @return the number of tag/value pairs fitting in a page, 0 if the last pair is alone and doesn't
 *         fit with the confirmation button
 */
static uint8_t getNbTagValuesInPage(uint8_t                           nbPairs,
                                    const nbgl_contentTagValueList_t *tagValueList,
                                    uint8_t                           startIndex,
                                    bool                              isSkippable,
                                    bool                              withTitle,
                                    bool                              hasConfirmationButton,
                                    bool                              hasDetailsButton,
                                    bool                             *requireSpecificDisplay)
{
    uint8_t  nbPairsInPage   = 0;
    uint16_t currentHeight   = PRE_TAG_VALUE_MARGIN;  // upper margin
    uint16_t maxUsableHeight = TAG_VALUE_AREA_HEIGHT;

    // if the review is skippable or has a title, it means that there is less height for tag/value
    // pairs: the small centering header becomes a touchable header
    if (isSkippable || withTitle) {
        maxUsableHeight -= TOUCHABLE_HEADER_BAR_HEIGHT - SMALL_CENTERING_HEADER;
    }
    // the title header has a separation line, after which nbgl_layoutAddTagValueList() puts
    // INTER_TAG_VALUE_MARGIN above the first pair
    if (withTitle) {
        currentHeight = INTER_TAG_VALUE_MARGIN;
    }

    *requireSpecificDisplay = false;
    while (nbPairsInPage < nbPairs) {
        const nbgl_layoutTagValue_t *pair;
        nbgl_font_id_e               value_font;
        uint16_t                     nbLines;

        // margin between pairs
        // 12 or 24 px between each tag/value pair
        if (nbPairsInPage > 0) {
            currentHeight += INTER_TAG_VALUE_MARGIN;
        }
        // fetch tag/value pair strings.
        pair = getTagValuePair(tagValueList, startIndex + nbPairsInPage);

        if (pair->forcePageStart && nbPairsInPage > 0) {
            // This pair must be at the top of a page
            break;
        }

        if (pair->centeredInfo) {
            if (nbPairsInPage > 0) {
                // This pair must be at the top of a page
                break;
            }
            else {
                // This pair is the only one of the page and has a specific display behavior
                nbPairsInPage           = 1;
                *requireSpecificDisplay = true;
                break;
            }
        }

        // value font, as in nbgl_layoutAddTagValueList(), from the smallCaseForValue of the given
        // list (the use cases give it with the one used to draw the page, the public helpers with
        // the one of the application)
        value_font = layoutGetTagValueFont(tagValueList->smallCaseForValue);
        // honor list-level nbMaxLinesForValue: when set, the value will be
        // displayed truncated to that many lines, so account for its
        // truncated height rather than its full height.
        // Caveat: review TAG_VALUE_LIST/TAG_VALUE_DETAILS pages always render
        // up to NB_MAX_LINES_IN_REVIEW lines, because the display path forces
        // nbMaxLinesForValue back to NB_MAX_LINES_IN_REVIEW (see
        // genericContextPreparePageContent / displayReviewPage). So a list-level
        // value smaller than NB_MAX_LINES_IN_REVIEW must NOT shorten the height
        // estimate here, otherwise the page gets under-allocated and content is
        // drawn off-screen. Only honor a value that the display will actually
        // apply (i.e. >= NB_MAX_LINES_IN_REVIEW).
        uint8_t listMaxLines = tagValueList->nbMaxLinesForValue;
        if ((listMaxLines > 0) && (listMaxLines < NB_MAX_LINES_IN_REVIEW)) {
            listMaxLines = 0;
        }
        // tag/value height (the max number of lines of the pair itself is never overridden, so it
        // is combined with the list one exactly as nbgl_layoutAddTagValueList() does)
        currentHeight
            += getTagValueHeight(pair, value_font, listMaxLines, tagValueList->wrapping, &nbLines);
        if ((currentHeight >= maxUsableHeight) || (nbLines > NB_MAX_LINES_IN_REVIEW)) {
            if (nbPairsInPage == 0) {
                // Pair too long to fit in a single screen
                // It will be the only one of the page and has a specific display behavior
                nbPairsInPage           = 1;
                *requireSpecificDisplay = true;
            }
            break;
        }
        nbPairsInPage++;
    }
    // if this is a TAG_VALUE_CONFIRM and we have reached the last pairs,
    // let's check if it still fits with a CONFIRMATION button, and if not,
    // remove the last pair. A lone pair gives 0: getNbPagesForContent() then
    // puts it alone in a page, and the buttons in the next one
    if (hasConfirmationButton && (nbPairsInPage == nbPairs)) {
        maxUsableHeight -= UP_FOOTER_BUTTON_HEIGHT;
        // a details button is drawn above the confirmation one
        if (hasDetailsButton) {
            maxUsableHeight -= SMALL_BUTTON_HEIGHT + BUTTON_MARGIN_Y;
        }
        else {
            // the button is centered in the up-footer, so the last value may use the margin above
            // it, keeping a TAG_VALUE_INTERVALE gap
            maxUsableHeight
                += (UP_FOOTER_BUTTON_HEIGHT - BUTTON_DIAMETER) / 2 - TAG_VALUE_INTERVALE;
        }
        if (currentHeight > maxUsableHeight) {
            nbPairsInPage--;
        }
    }
    // do the same with just a details button (the pages before the last one of a TAG_VALUE_CONFIRM
    // are drawn without it)
    else if (hasDetailsButton && !hasConfirmationButton) {
        maxUsableHeight -= (SMALL_BUTTON_RADIUS * 2);
        if ((currentHeight > maxUsableHeight) && (nbPairsInPage > 1)) {
            nbPairsInPage--;
        }
    }
    return nbPairsInPage;
}

/**
 * @brief computes the number of tag/values pairs displayable in a details page, with the given list
 * of tag/value pairs
 *
 * @param nbPairs number of tag/value pairs to use in \b tagValueList
 * @param tagValueList list of tag/value pairs
 * @param startIndex first index to consider in \b tagValueList (relative to the startIndex of
 *        \b tagValueList when its pairs are retrieved with its callback)
 * @return the number of tag/value pairs fitting in a page
 */
static uint8_t getNbTagValuesInDetailsPage(uint8_t                           nbPairs,
                                           const nbgl_contentTagValueList_t *tagValueList,
                                           uint8_t                           startIndex)
{
    uint8_t  nbPairsInPage   = 0;
    uint16_t currentHeight   = PRE_TAG_VALUE_MARGIN;  // upper margin
    uint16_t maxUsableHeight = TAG_VALUE_AREA_HEIGHT;

    while (nbPairsInPage < nbPairs) {
        const nbgl_layoutTagValue_t *pair;
        uint16_t                     nbLines;

        // margin between pairs
        // 12 or 24 px between each tag/value pair
        if (nbPairsInPage > 0) {
            currentHeight += INTER_TAG_VALUE_MARGIN;
        }
        // fetch tag/value pair strings.
        pair = getTagValuePair(tagValueList, startIndex + nbPairsInPage);

        // tag/value height, with the parameters used by displayTagValueListModalPage() to draw it:
        // small case (so bold font) for values, wrapping of the details context, no list limit
        currentHeight
            += getTagValueHeight(pair, SMALL_BOLD_FONT, 0, detailsContext.wrapping, &nbLines);

        // we have reached the maximum height, it means than there are to many pairs
        if (currentHeight >= maxUsableHeight) {
            if (nbPairsInPage == 0) {
                // Pair too long to fit in a single page: it is the only one of the page, otherwise
                // it would never be displayed (and the pages would all be empty). Its value is
                // truncated to fit (see getNbLinesInDetailsPage())
                nbPairsInPage = 1;
            }
            break;
        }
        nbPairsInPage++;
    }
    // never return 0, otherwise the modal pages would be empty: a lone pair too tall to fit in a
    // page must still occupy this page
    if ((nbPairsInPage == 0) && (nbPairs > 0)) {
        nbPairsInPage = 1;
    }
    return nbPairsInPage;
}

/**
 * @brief computes the max number of lines of the value of the given tag/value pair, so that it fits
 * alone in a details page (drawn by displayTagValueListModalPage())
 *
 * @param pair tag/value pair
 * @return the max number of lines of the value, or 0 if the whole value fits
 */
/**
 * @brief checks whether the given tag/value pair fits alone in a details page (drawn by
 * displayTagValueListModalPage()) without being truncated, with the same height computation as
 * getNbTagValuesInDetailsPage() and getNbLinesInDetailsPage()
 *
 * @param pair tag/value pair
 * @param wrapping wrapping of the details page
 * @return true if the whole pair fits in the page
 */
static bool isPairFittingInDetailsPage(const nbgl_contentTagValue_t *pair, bool wrapping)
{
    uint16_t nbLines;

    return (PRE_TAG_VALUE_MARGIN + getTagValueHeight(pair, SMALL_BOLD_FONT, 0, wrapping, &nbLines))
           < TAG_VALUE_AREA_HEIGHT;
}

static uint8_t getNbLinesInDetailsPage(const nbgl_contentTagValue_t *pair)
{
    const uint16_t lineHeight = nbgl_getFontLineHeight(SMALL_BOLD_FONT);
    uint16_t       nbLines;
    // same height as in getNbTagValuesInDetailsPage()
    uint16_t height
        = PRE_TAG_VALUE_MARGIN
          + getTagValueHeight(pair, SMALL_BOLD_FONT, 0, detailsContext.wrapping, &nbLines);

    if (height < TAG_VALUE_AREA_HEIGHT) {
        return 0;
    }
    // height of the pair without its value
    height -= nbLines * lineHeight;
    if ((height + lineHeight) >= TAG_VALUE_AREA_HEIGHT) {
        // tag too long to even display a line of value: display at least one line
        return 1;
    }
    return (TAG_VALUE_AREA_HEIGHT - 1 - height) / lineHeight;
}

static uint8_t getNbPagesForContent(const nbgl_content_t *content,
                                    uint8_t               pageIdxStart,
                                    bool                  isLast,
                                    bool                  isSkippable)
{
    uint8_t nbElements = 0;
    uint8_t nbPages    = 0;
    uint8_t nbElementsInPage;
    uint8_t elemIdx = 0;
    bool    flag;

    nbElements = getContentNbElement(content);

    // the pages of a TAG_VALUE_LIST are drawn with smallCaseForValue forced to false (see
    // genericContextPreparePageContent()), so its pairs must be measured the same way
    nbgl_contentTagValueList_t drawnList = {0};
    if (content->type == TAG_VALUE_LIST) {
        drawnList                   = content->content.tagValueList;
        drawnList.smallCaseForValue = false;
    }

    while (nbElements > 0) {
        flag = 0;
        // if the current page is not the first one (or last), a navigation bar exists
        bool hasNav = !isLast || (pageIdxStart > 0) || (elemIdx > 0);
        if (content->type == TAG_VALUE_LIST) {
            nbElementsInPage = getNbTagValuesInPage(nbElements,
                                                    &drawnList,
                                                    elemIdx,
                                                    isSkippable,
                                                    pageTitle != NULL,
                                                    false,
                                                    false,
                                                    &flag);
        }
        else if (content->type == TAG_VALUE_CONFIRM) {
            nbElementsInPage = getNbTagValuesInPage(
                nbElements,
                &content->content.tagValueConfirm.tagValueList,
                elemIdx,
                isSkippable,
                pageTitle != NULL,
                isLast,
                !isLast || (content->content.tagValueConfirm.detailsButtonText != NULL),
                &flag);
            // the last pair doesn't fit with the buttons: it is drawn alone in a page as in a
            // TAG_VALUE_LIST (so measured the same way), without being consumed, and the buttons in
            // the next page, which consumes it (with the flag set). This needs one more page,
            // only possible if the page count can't wrap
            if ((nbElementsInPage == 0) && ((pageIdxStart + nbPages + 2) <= UINT8_MAX)) {
                nbgl_contentTagValueList_t pairList = content->content.tagValueConfirm.tagValueList;
                pairList.smallCaseForValue          = false;
                getNbTagValuesInPage(
                    1, &pairList, elemIdx, isSkippable, pageTitle != NULL, false, false, &flag);
                genericContextSetPageInfo(pageIdxStart + nbPages, 0, flag);
                nbPages++;
                nbElementsInPage = 1;
                flag             = true;
            }
            else {
                // on the last page, the flag is only used by the pages split above (else the pair
                // stays with the buttons). Before, it tells a pair too tall for a page
                flag             = flag && (nbElementsInPage < nbElements);
                nbElementsInPage = MAX(nbElementsInPage, 1);
            }
        }
        else if (content->type == INFOS_LIST) {
            nbElementsInPage
                = getNbInfosInPage(nbElements, &content->content.infosList, elemIdx, hasNav);
        }
        else if (content->type == SWITCHES_LIST) {
            nbElementsInPage
                = getNbSwitchesInPage(nbElements, &content->content.switchesList, elemIdx, hasNav);
        }
        else if (content->type == BARS_LIST) {
            nbElementsInPage
                = getNbBarsInPage(nbElements, &content->content.barsList, elemIdx, hasNav);
        }
        else if (content->type == CHOICES_LIST) {
            nbElementsInPage = nbgl_useCaseGetNbChoicesInPage(
                nbElements, &content->content.choicesList, elemIdx, hasNav);
        }
        else {
            nbElementsInPage = MIN(nbMaxElementsPerContentType[content->type], nbElements);
        }
        // every page must consume at least one element, otherwise this loop never ends
        if (nbElementsInPage == 0) {
            LOG_WARN(USE_CASE_LOGGER,
                     "getNbPagesForContent(): element %d doesn't fit in a page\n",
                     elemIdx);
            nbElementsInPage = 1;
        }

        elemIdx += nbElementsInPage;
        genericContextSetPageInfo(pageIdxStart + nbPages, nbElementsInPage, flag);
        nbElements -= nbElementsInPage;
        nbPages++;
    }

    return nbPages;
}

static uint8_t getNbPagesForGenericContents(const nbgl_genericContents_t *genericContents,
                                            uint8_t                       pageIdxStart,
                                            bool                          isSkippable)
{
    uint8_t               nbPages = 0;
    nbgl_content_t        content = {0};
    const nbgl_content_t *p_content;

    for (int i = 0; i < genericContents->nbContents; i++) {
        p_content = getContentAtIdx(genericContents, i, &content);
        if (p_content == NULL) {
            return 0;
        }
        nbPages += getNbPagesForContent(p_content,
                                        pageIdxStart + nbPages,
                                        (i == (genericContents->nbContents - 1)),
                                        isSkippable);
    }

    return nbPages;
}

static void prepareAddressConfirmationPages(const char                       *address,
                                            const nbgl_contentTagValueList_t *tagValueList,
                                            nbgl_content_t                   *firstPageContent,
                                            nbgl_content_t                   *secondPageContent)
{
    nbgl_contentTagValueConfirm_t *tagValueConfirm;
    uint8_t                        nbAddressChunks;

    // Split the address into one or more chunks, each occupying its own page.
    // Each chunk-pair points into `address` at the chunk's start offset; the
    // list-level nbMaxLinesForValue (set further down when nbAddressChunks > 1)
    // bounds the rendered slice to NB_MAX_LINES_IN_REVIEW lines, so successive
    // chunks visually pick up where the previous left off. forcePageStart on
    // all but the first chunk ensures each chunk starts a fresh page.
    // The address is never truncated: callers reject it beforehand (see isAddressReviewable())
    // if it needs more than ADDR_VERIF_NB_PAIRS chunks.
    nbAddressChunks = nbgl_getTextNbPagesInWidth(
        LARGE_MEDIUM_FONT, address, NB_MAX_LINES_IN_REVIEW, AVAILABLE_WIDTH);
    // Defensive bound (should never trigger thanks to isAddressReviewable())
    if (nbAddressChunks > ADDR_VERIF_NB_PAIRS) {
        nbAddressChunks = ADDR_VERIF_NB_PAIRS;
    }
    {
        const char *chunkStart = address;
        for (uint8_t i = 0; i < nbAddressChunks; i++) {
            addressConfirmationContext.tagValuePairs[i].item           = "Address";
            addressConfirmationContext.tagValuePairs[i].value          = chunkStart;
            addressConfirmationContext.tagValuePairs[i].forcePageStart = (i > 0);
            if (i + 1 < nbAddressChunks) {
                uint16_t len = 0;
                nbgl_getTextMaxLenInNbLines(LARGE_MEDIUM_FONT,
                                            chunkStart,
                                            AVAILABLE_WIDTH,
                                            NB_MAX_LINES_IN_REVIEW,
                                            &len,
                                            false);
                chunkStart += len;
            }
        }
    }
    addressConfirmationContext.nbPairs = nbAddressChunks;

    // First page
    firstPageContent->type = TAG_VALUE_CONFIRM;
    tagValueConfirm        = &firstPageContent->content.tagValueConfirm;

#ifdef NBGL_QRCODE
    tagValueConfirm->detailsButtonIcon = &QRCODE_ICON;
    // only pack extras on the address page when the address itself fits on a
    // single page; for multi-chunk addresses, extras go to their own second page
    if ((tagValueList != NULL) && (nbAddressChunks == 1)
        && (tagValueList->nbPairs < ADDR_VERIF_NB_PAIRS)) {
        nbgl_contentTagValueList_t tmpList = {0};
        bool                       flag;
        // copy in intermediate structure
        for (uint8_t i = 0; i < tagValueList->nbPairs; i++) {
            memcpy(&addressConfirmationContext.tagValuePairs[1 + i],
                   &tagValueList->pairs[i],
                   sizeof(nbgl_contentTagValue_t));
            addressConfirmationContext.nbPairs++;
        }
        // check how many can fit in a page
        memcpy(&tmpList, tagValueList, sizeof(nbgl_contentTagValueList_t));
        tmpList.nbPairs = addressConfirmationContext.nbPairs;
        tmpList.pairs   = addressConfirmationContext.tagValuePairs;
        // the page is drawn with smallCaseForValue set to false (see below)
        tmpList.smallCaseForValue = false;
        // the QR icon sits next to "Confirm", in the same footer row: no extra height
        addressConfirmationContext.nbPairs = getNbTagValuesInPage(
            addressConfirmationContext.nbPairs, &tmpList, 0, false, false, true, false, &flag);
        // if they don't all fit, keep only the address
        if (tmpList.nbPairs > addressConfirmationContext.nbPairs) {
            addressConfirmationContext.nbPairs = 1;
        }
    }
    else {
        tagValueConfirm->detailsButtonText = NULL;
    }
    tagValueConfirm->detailsButtonToken = ADDRESS_QRCODE_BUTTON_TOKEN;
#else   // NBGL_QRCODE
    tagValueConfirm->detailsButtonText = NULL;
    tagValueConfirm->detailsButtonIcon = NULL;
#endif  // NBGL_QRCODE
    tagValueConfirm->tuneId                         = TUNE_TAP_CASUAL;
    tagValueConfirm->tagValueList.nbPairs           = addressConfirmationContext.nbPairs;
    tagValueConfirm->tagValueList.pairs             = addressConfirmationContext.tagValuePairs;
    tagValueConfirm->tagValueList.smallCaseForValue = false;
    // when the address spans multiple chunks, cap each pair's rendered value
    // at NB_MAX_LINES_IN_REVIEW lines so each chunk-pair occupies exactly one page
    tagValueConfirm->tagValueList.nbMaxLinesForValue
        = (nbAddressChunks > 1) ? NB_MAX_LINES_IN_REVIEW : 0;
    tagValueConfirm->tagValueList.hideEndOfLastLine = false;
    tagValueConfirm->tagValueList.wrapping          = false;

    // Number of extras left to place on a second page
    uint8_t extrasPlaced
        = (tagValueList != NULL) ? (addressConfirmationContext.nbPairs - nbAddressChunks) : 0;
    bool extrasNeedSecondPage = (tagValueList != NULL) && (tagValueList->nbPairs > extrasPlaced);

    if (extrasNeedSecondPage) {
        tagValueConfirm->detailsButtonText = "Show as QR";
        tagValueConfirm->confirmationText  = NULL;
        // the second page is dedicated to the extended tag/value pairs
        secondPageContent->type            = TAG_VALUE_CONFIRM;
        tagValueConfirm                    = &secondPageContent->content.tagValueConfirm;
        tagValueConfirm->confirmationText  = "Confirm";
        tagValueConfirm->confirmationToken = CONFIRM_TOKEN;
        tagValueConfirm->detailsButtonText = NULL;
        tagValueConfirm->detailsButtonIcon = NULL;
        tagValueConfirm->tuneId            = TUNE_TAP_CASUAL;
        memcpy(&tagValueConfirm->tagValueList, tagValueList, sizeof(nbgl_contentTagValueList_t));
        tagValueConfirm->tagValueList.nbPairs = tagValueList->nbPairs - extrasPlaced;
        tagValueConfirm->tagValueList.pairs   = &tagValueList->pairs[extrasPlaced];
    }
    else {
        // otherwise no tap to continue but a confirmation button
        tagValueConfirm->confirmationText  = "Confirm";
        tagValueConfirm->confirmationToken = CONFIRM_TOKEN;
    }
}

#ifndef NBGL_NO_HOME
static void bundleNavStartHome(void)
{
    nbgl_homeAndSettingsContext_t *context = &bundleNavContext.homeAndSettings;

    useCaseHomeExt(context->appName,
                   context->appIcon,
                   context->tagline,
                   context->settingContents != NULL ? true : false,
                   &context->homeAction,
                   bundleNavStartSettings,
                   context->quitCallback);
    genericContext.type = USE_CASE_IDLE;
}

static void bundleNavStartSettings(void)
{
    bundleNavStartSettingsAtPage(0);
}
#else   // NBGL_NO_HOME
// No Home page: the app draws an empty page and waits for APDUs
static void bundleNavStartIdle(void)
{
    nbgl_layoutDescription_t layoutDescription = {0};

    reset_callbacks_and_context();
    genericContext.type = USE_CASE_IDLE;

    genericContext.backgroundLayout = nbgl_layoutGet(&layoutDescription);
    nbgl_layoutDraw(genericContext.backgroundLayout);
    nbgl_refreshSpecial(FULL_COLOR_PARTIAL_REFRESH);
}
#endif  // NBGL_NO_HOME

static void bundleNavStartSettingsAtPage(uint8_t initSettingPage)
{
    nbgl_homeAndSettingsContext_t *context = &bundleNavContext.homeAndSettings;

    nbgl_useCaseGenericSettings(context->appName,
                                initSettingPage,
                                context->settingContents,
                                context->infosList,
#ifdef NBGL_NO_HOME
                                bundleNavStartIdle);
#else   // NBGL_NO_HOME
                                bundleNavStartHome);
#endif  // NBGL_NO_HOME
}

static void bundleNavReviewConfirmRejection(void)
{
    bundleNavContext.review.choiceCallback(false);
}

static void bundleNavReviewAskRejectionConfirmation(nbgl_operationType_t operationType,
                                                    nbgl_callback_t      callback)
{
    const char *title;
    const char *confirmText;
    // clear skip and blind bits
    operationType
        &= ~(SKIPPABLE_OPERATION | BLIND_OPERATION | RISKY_OPERATION | NO_THREAT_OPERATION);
    if (operationType == TYPE_TRANSACTION) {
        title       = "Reject transaction?";
        confirmText = "Go back to transaction";
    }
    else if (operationType == TYPE_MESSAGE) {
        title       = "Reject message?";
        confirmText = "Go back to message";
    }
    else {
        title       = "Reject operation?";
        confirmText = "Go back to operation";
    }

    // display a choice to confirm/cancel rejection
    nbgl_useCaseConfirm(title, NULL, "Yes, reject", confirmText, callback);
}

static void bundleNavReviewChoice(bool confirm)
{
    if (confirm) {
        bundleNavContext.review.choiceCallback(true);
    }
    else {
        bundleNavReviewAskRejectionConfirmation(bundleNavContext.review.operationType,
                                                bundleNavReviewConfirmRejection);
    }
}

static void bundleNavReviewStreamingConfirmRejection(void)
{
    bundleNavContext.reviewStreaming.choiceCallback(false);
}

static void bundleNavReviewStreamingChoice(bool confirm)
{
    if (confirm) {
        bundleNavContext.reviewStreaming.choiceCallback(true);
    }
    else {
        bundleNavReviewAskRejectionConfirmation(bundleNavContext.reviewStreaming.operationType,
                                                bundleNavReviewStreamingConfirmRejection);
    }
}

// function used to display the details in modal (from Choice with details or from Customized
// security report) it can be either a single page with text or QR code, or a list of touchable bars
// leading to single pages
static nbgl_layout_t *displayModalDetails(const nbgl_warningDetails_t *details, uint8_t token)
{
    nbgl_layoutDescription_t layoutDescription = {.modal            = true,
                                                  .withLeftBorder   = true,
                                                  .onActionCallback = modalLayoutTouchCallback,
                                                  .tapActionText    = NULL};
    nbgl_layoutHeader_t      headerDesc        = {.type               = HEADER_BACK_AND_TEXT,
                                                  .separationLine     = true,
                                                  .backAndText.icon   = NULL,
                                                  .backAndText.tuneId = TUNE_TAP_CASUAL,
                                                  .backAndText.token  = token};
    uint8_t                  i;
    nbgl_layout_t           *layout;

    layout                      = nbgl_layoutGet(&layoutDescription);
    headerDesc.backAndText.text = details->title;
    if (details->type == LEFT_CONTENT_WARNING) {
        headerDesc.separationLine = false;
    }
    nbgl_layoutAddHeader(layout, &headerDesc);
    if (details->type == BAR_LIST_WARNING) {
        // if more than one warning, so use a list of touchable bars
        for (i = 0; i < details->barList.nbBars; i++) {
            nbgl_layoutBar_t bar = {0};
            bar.text             = details->barList.texts[i];
            bar.subText          = details->barList.subTexts[i];
            // Only assign a right icon if the bar is clickable (i.e. has details to display)
            if ((details->barList.details)
                && (details->barList.details[i].type != NO_TYPE_WARNING)) {
                bar.iconRight = &PUSH_ICON;
            }
            // Left icon is optional, only set if provided by the warning details
            if (details->barList.icons != NULL) {
                bar.iconLeft = details->barList.icons[i];
            }
            bar.token  = FIRST_WARN_BAR_TOKEN + i;
            bar.tuneId = TUNE_TAP_CASUAL;
            nbgl_layoutAddTouchableBar(layout, &bar);
            nbgl_layoutAddSeparationLine(layout);
        }
    }
    else if (details->type == QRCODE_WARNING) {
#ifdef NBGL_QRCODE
        // display a QR Code
        nbgl_layoutAddQRCode(layout, &details->qrCode);
#endif  // NBGL_QRCODE
        headerDesc.backAndText.text = details->title;
    }
    else if (details->type == CENTERED_INFO_WARNING) {
        // display a centered info
        nbgl_layoutAddContentCenter(layout, &details->centeredInfo);
        headerDesc.separationLine = false;
    }
    else if (details->type == LEFT_CONTENT_WARNING) {
        nbgl_layoutAddLeftContent(layout, &details->leftContent);
    }
    nbgl_layoutDraw(layout);
    nbgl_refresh();
    return layout;
}

// function used to display the security level page in modal
// it can be either a single page with text or QR code, or a list of touchable bars leading
// to single pages
static void displaySecurityReport(uint32_t set)
{
    nbgl_layoutDescription_t layoutDescription = {.modal            = true,
                                                  .withLeftBorder   = true,
                                                  .onActionCallback = modalLayoutTouchCallback,
                                                  .tapActionText    = NULL};
    nbgl_layoutHeader_t      headerDesc        = {.type               = HEADER_BACK_AND_TEXT,
                                                  .separationLine     = true,
                                                  .backAndText.icon   = NULL,
                                                  .backAndText.tuneId = TUNE_TAP_CASUAL,
                                                  .backAndText.token  = DISMISS_WARNING_TOKEN};
    nbgl_layoutFooter_t      footerDesc
        = {.type = FOOTER_EMPTY, .separationLine = false, .emptySpace.height = 0};
    uint8_t     i;
    const char *provider;

    reviewWithWarnCtx.modalLayout = nbgl_layoutGet(&layoutDescription);

    // display a list of touchable bars in some conditions:
    // - we must be in the first level of security report
    // - and be in the review itself (not from the intro/warning screen)
    //
    if ((reviewWithWarnCtx.securityReportLevel == 1) && (!reviewWithWarnCtx.isIntro)) {
        for (i = 0; i < NB_WARNING_TYPES; i++) {
            // Skip GATED_SIGNING_WARN from security report bars
            if ((i != GATED_SIGNING_WARN)
                && (reviewWithWarnCtx.warning->predefinedSet & (1 << i))) {
                nbgl_layoutBar_t bar = {0};
                if ((i == BLIND_SIGNING_WARN) || (i == W3C_NO_THREAT_WARN) || (i == W3C_ISSUE_WARN)
                    || (reviewWithWarnCtx.warning->providerMessage == NULL)) {
                    bar.subText = securityReportItems[i].subText;
                }
                else {
                    bar.subText = reviewWithWarnCtx.warning->providerMessage;
                }
                bar.text = securityReportItems[i].text;
                if (i != W3C_NO_THREAT_WARN) {
                    bar.iconRight = &PUSH_ICON;
                    bar.token     = FIRST_WARN_BAR_TOKEN + i;
                    bar.tuneId    = TUNE_TAP_CASUAL;
                }
                else {
                    bar.token = NBGL_INVALID_TOKEN;
                }
                bar.iconLeft = securityReportItems[i].icon;
                nbgl_layoutAddTouchableBar(reviewWithWarnCtx.modalLayout, &bar);
                nbgl_layoutAddSeparationLine(reviewWithWarnCtx.modalLayout);
            }
        }
        headerDesc.backAndText.text = "Security report";
        nbgl_layoutAddHeader(reviewWithWarnCtx.modalLayout, &headerDesc);
        nbgl_layoutDraw(reviewWithWarnCtx.modalLayout);
        nbgl_refresh();
        return;
    }
    if (reviewWithWarnCtx.warning && reviewWithWarnCtx.warning->reportProvider) {
        provider = reviewWithWarnCtx.warning->reportProvider;
    }
    else {
        provider = "[unknown]";
    }
    if ((set & (1 << W3C_THREAT_DETECTED_WARN)) || (set & (1 << W3C_RISK_DETECTED_WARN))) {
        // use the second half of tmpString for strings (the first half may be used by the
        // underlying warning page)
        const size_t destSize = W3C_DESCRIPTION_MAX_LEN / 2;
        char        *destStr  = tmpString + destSize;
        // remaining size in destStr
        size_t destLen = destSize;
        int    len;
#ifdef NBGL_QRCODE
        const char *reportUrl = reviewWithWarnCtx.warning->reportUrl;
        // add "https://" as prefix of the given URL, and only display the QR Code if the whole
        // URL fits, to never encode a truncated URL
        len = (reportUrl != NULL) ? snprintf(destStr, destLen, "https://%s", reportUrl) : -1;
        if ((len >= 0) && ((size_t) len < destLen)) {
            nbgl_layoutQRCode_t qrCode = {.url      = destStr,
                                          .text1    = reportUrl,
                                          .text2    = "Scan to view full report",
                                          .centered = true,
                                          .offsetY  = 0};
            nbgl_layoutAddQRCode(reviewWithWarnCtx.modalLayout, &qrCode);
            footerDesc.emptySpace.height = 24;
            // use the next part of destStr for back bar text
            destStr += len + 1;
            destLen -= len + 1;
        }
        else if (reportUrl != NULL) {
            // URL too long to be encoded, only display it as text
            nbgl_contentCenter_t info = {0};
            info.smallTitle           = "View full report at:";
            info.description          = reportUrl;
            nbgl_layoutAddContentCenter(reviewWithWarnCtx.modalLayout, &info);
            footerDesc.emptySpace.height = SMALL_CENTERING_HEADER;
        }
#endif  // NBGL_QRCODE
        // use a default back bar text if the given provider doesn't fit
        len = (destLen > 0) ? snprintf(destStr, destLen, "%s report", provider) : -1;
        if ((len >= 0) && ((size_t) len < destLen)) {
            headerDesc.backAndText.text = destStr;
        }
        else {
            headerDesc.backAndText.text = "Security report";
        }
    }
    else if (set & (1 << BLIND_SIGNING_WARN)) {
        // display a centered if in review
        nbgl_contentCenter_t info = {0};
        info.icon                 = &LARGE_WARNING_ICON;
        info.title                = "This transaction cannot be Clear Signed";
        info.description
            = "This transaction or message cannot be decoded fully. If you choose to sign, you "
              "could be authorizing malicious actions that can drain your wallet.\n\nLearn more: "
              "ledger.com/e8";
        nbgl_layoutAddContentCenter(reviewWithWarnCtx.modalLayout, &info);
        footerDesc.emptySpace.height = SMALL_CENTERING_HEADER;
        headerDesc.separationLine    = false;
    }
    else if (set & (1 << W3C_ISSUE_WARN)) {
        // if W3 Checks issue, display a centered info
        nbgl_contentCenter_t info = {0};
        info.icon                 = &LARGE_WARNING_ICON;
        info.title                = "Transaction Check unavailable";
        info.description
            = "If you're not using the Ledger Wallet app, Transaction Check might not work. If "
              "you "
              "are using Ledger Wallet, reject the transaction and try again.\n\nGet help at "
              "ledger.com/e11";
        nbgl_layoutAddContentCenter(reviewWithWarnCtx.modalLayout, &info);
        footerDesc.emptySpace.height = SMALL_CENTERING_HEADER;
        headerDesc.separationLine    = false;
    }
    nbgl_layoutAddHeader(reviewWithWarnCtx.modalLayout, &headerDesc);
    if (footerDesc.emptySpace.height > 0) {
        nbgl_layoutAddExtendedFooter(reviewWithWarnCtx.modalLayout, &footerDesc);
    }
    nbgl_layoutDraw(reviewWithWarnCtx.modalLayout);
    nbgl_refresh();
}

// function used to display the security level page in modal
// it can be either a single page with text or QR code, or a list of touchable bars leading
// to single pages
static void displayCustomizedSecurityReport(const nbgl_warningDetails_t *details)
{
    reviewWithWarnCtx.modalLayout = displayModalDetails(details, DISMISS_WARNING_TOKEN);
}

// function used to display the initial warning page when starting a "review with warning"
static void displayInitialWarning(void)
{
    // Play notification sound
#ifdef HAVE_PIEZO_SOUND
    tune_index_e tune = TUNE_RESERVED;
#endif  // HAVE_PIEZO_SOUND
    // clang-format off
    nbgl_layoutDescription_t   layoutDescription = {0};
    nbgl_layoutChoiceButtons_t buttonsInfo       = {.bottomText = "Continue anyway",
                                                    .token      = WARNING_CHOICE_TOKEN,
                                                    .topText    = "Back to safety",
                                                    .style      = ROUNDED_AND_FOOTER_STYLE,
                                                    .tuneId     = TUNE_TAP_CASUAL};
    nbgl_layoutHeader_t        headerDesc        = {.type              = HEADER_EMPTY,
                                                    .emptySpace.height = MEDIUM_CENTERING_HEADER};
    uint32_t set = reviewWithWarnCtx.warning->predefinedSet & ~((1 << W3C_NO_THREAT_WARN) | (1 << W3C_ISSUE_WARN));
    // clang-format on

    bool isBlindSigningOnly
        = (set != 0) && ((set & ~((1 << BLIND_SIGNING_WARN) | (1 << GATED_SIGNING_WARN))) == 0);
    reviewWithWarnCtx.isIntro = true;

    layoutDescription.withLeftBorder   = true;
    layoutDescription.onActionCallback = layoutTouchCallback;
    reviewWithWarnCtx.layoutCtx        = nbgl_layoutGet(&layoutDescription);

    nbgl_layoutAddHeader(reviewWithWarnCtx.layoutCtx, &headerDesc);
    if (reviewWithWarnCtx.warning->predefinedSet != 0) {
        // icon is different in casee of Blind Siging or Gated Signing
        nbgl_layoutAddTopRightButton(reviewWithWarnCtx.layoutCtx,
                                     isBlindSigningOnly ? &INFO_I_ICON : &QRCODE_ICON,
                                     WARNING_BUTTON_TOKEN,
                                     TUNE_TAP_CASUAL);
    }
    else if (reviewWithWarnCtx.warning->introTopRightIcon != NULL) {
        nbgl_layoutAddTopRightButton(reviewWithWarnCtx.layoutCtx,
                                     reviewWithWarnCtx.warning->introTopRightIcon,
                                     WARNING_BUTTON_TOKEN,
                                     TUNE_TAP_CASUAL);
    }
    // add main content
    // if predefined content is configured, use it preferably
    if (reviewWithWarnCtx.warning->predefinedSet != 0) {
        nbgl_contentCenter_t info = {0};

        const char *provider;

        // default icon
        info.icon = &LARGE_WARNING_ICON;

        // use small title only if not Blind signing and not Gated signing
        if (isBlindSigningOnly == false) {
            if (reviewWithWarnCtx.warning->reportProvider) {
                provider = reviewWithWarnCtx.warning->reportProvider;
            }
            else {
                provider = "[unknown]";
            }
            info.smallTitle = tmpString;
            snprintf(tmpString, W3C_DESCRIPTION_MAX_LEN, "Detected by %s", provider);
        }

        // If Blind Signing or Gated Signing
        if (isBlindSigningOnly) {
            info.title = "Blind signing ahead";
            if (set & (1 << GATED_SIGNING_WARN)) {
                info.description
                    = "If you sign this transaction, you could lose your assets. "
                      "Explore safer alternatives: ledger.com/integrated-apps";
                buttonsInfo.bottomText = "Accept risk and continue";
            }
            else {
                info.description
                    = "This transaction's details are not fully verifiable. If you sign, you could "
                      "lose all your assets.";
                buttonsInfo.bottomText = "Continue anyway";
            }
#ifdef HAVE_PIEZO_SOUND
            tune = TUNE_NEUTRAL;
#endif  // HAVE_PIEZO_SOUND
        }
        else if (set & (1 << W3C_THREAT_DETECTED_WARN)) {
            info.title = "Critical threat";
            if (reviewWithWarnCtx.warning->providerMessage == NULL) {
                info.description = "Unidentified threat";
            }
            else {
                info.description = reviewWithWarnCtx.warning->providerMessage;
            }
            buttonsInfo.bottomText = "Accept threat and continue";
#ifdef HAVE_PIEZO_SOUND
            tune = TUNE_ERROR;
#endif  // HAVE_PIEZO_SOUND
        }
        else if (set & (1 << W3C_RISK_DETECTED_WARN)) {
            info.title = "Potential risk";
            if (reviewWithWarnCtx.warning->providerMessage == NULL) {
                info.description = "Unidentified risk";
            }
            else {
                info.description = reviewWithWarnCtx.warning->providerMessage;
            }
            buttonsInfo.bottomText = "Accept risk and continue";
#ifdef HAVE_PIEZO_SOUND
            tune = TUNE_NEUTRAL;
#endif  // HAVE_PIEZO_SOUND
        }
        nbgl_layoutAddContentCenter(reviewWithWarnCtx.layoutCtx, &info);
    }
    else if (reviewWithWarnCtx.warning->info != NULL) {
        // if no predefined content, use custom one
        nbgl_layoutAddContentCenter(reviewWithWarnCtx.layoutCtx, reviewWithWarnCtx.warning->info);
#ifdef HAVE_PIEZO_SOUND
        tune = TUNE_LOOK_AT_ME;
#endif  // HAVE_PIEZO_SOUND
    }
    // add button and footer on bottom
    nbgl_layoutAddChoiceButtons(reviewWithWarnCtx.layoutCtx, &buttonsInfo);

#ifdef HAVE_PIEZO_SOUND
    if (tune != TUNE_RESERVED) {
        os_io_seph_cmd_piezo_play_tune(tune);
    }
#endif  // HAVE_PIEZO_SOUND
    nbgl_layoutDraw(reviewWithWarnCtx.layoutCtx);
    nbgl_refresh();
}

// function used to display the prelude when starting a "review with warning"
static void displayPrelude(void)
{
    // clang-format off
    nbgl_layoutDescription_t   layoutDescription = {0};
    nbgl_layoutChoiceButtons_t buttonsInfo
        = {.bottomText = reviewWithWarnCtx.warning->prelude->footerText,
           .token      = PRELUDE_CHOICE_TOKEN,
           .topText    = reviewWithWarnCtx.warning->prelude->buttonText,
           .style      = ROUNDED_AND_FOOTER_STYLE,
           .tuneId     = TUNE_TAP_CASUAL};
    nbgl_layoutHeader_t headerDesc = {.type              = HEADER_EMPTY,
                                      .emptySpace.height = MEDIUM_CENTERING_HEADER};
    // clang-format on

    reviewWithWarnCtx.isIntro = true;

    layoutDescription.withLeftBorder   = true;
    layoutDescription.onActionCallback = layoutTouchCallback;
    reviewWithWarnCtx.layoutCtx        = nbgl_layoutGet(&layoutDescription);

    nbgl_layoutAddHeader(reviewWithWarnCtx.layoutCtx, &headerDesc);
    // add centered content
    nbgl_contentCenter_t info = {0};

    // default icon
    info.icon = reviewWithWarnCtx.warning->prelude->icon;

    info.title       = reviewWithWarnCtx.warning->prelude->title;
    info.description = reviewWithWarnCtx.warning->prelude->description;
    nbgl_layoutAddContentCenter(reviewWithWarnCtx.layoutCtx, &info);

    // add button and footer on bottom
    nbgl_layoutAddChoiceButtons(reviewWithWarnCtx.layoutCtx, &buttonsInfo);

#ifdef HAVE_PIEZO_SOUND
    os_io_seph_cmd_piezo_play_tune(TUNE_LOOK_AT_ME);
#endif  // HAVE_PIEZO_SOUND
    nbgl_layoutDraw(reviewWithWarnCtx.layoutCtx);
    nbgl_refresh();
}

// function to factorize code for reviews tipbox
static void initWarningTipBox(const nbgl_tipBox_t *tipBox)
{
    const char *predefinedTipBoxText = NULL;

    // if warning is valid and a warning requires a tip-box
    if (reviewWithWarnCtx.warning) {
        if (reviewWithWarnCtx.warning->predefinedSet & (1 << W3C_ISSUE_WARN)) {
            if (reviewWithWarnCtx.warning->predefinedSet & (1 << BLIND_SIGNING_WARN)) {
                predefinedTipBoxText = "Transaction Check unavailable.\nBlind signing required.";
            }
            else {
                predefinedTipBoxText = "Transaction Check unavailable";
            }
        }
        else if (reviewWithWarnCtx.warning->predefinedSet & (1 << W3C_THREAT_DETECTED_WARN)) {
            if (reviewWithWarnCtx.warning->predefinedSet & (1 << BLIND_SIGNING_WARN)) {
                predefinedTipBoxText = "Critical threat detected.\nBlind signing required.";
            }
            else {
                predefinedTipBoxText = "Critical threat detected.";
            }
        }
        else if (reviewWithWarnCtx.warning->predefinedSet & (1 << W3C_RISK_DETECTED_WARN)) {
            if (reviewWithWarnCtx.warning->predefinedSet & (1 << BLIND_SIGNING_WARN)) {
                predefinedTipBoxText = "Potential risk detected.\nBlind signing required.";
            }
            else {
                predefinedTipBoxText = "Potential risk detected.";
            }
        }
        else if (reviewWithWarnCtx.warning->predefinedSet & (1 << W3C_NO_THREAT_WARN)) {
            if (reviewWithWarnCtx.warning->predefinedSet & (1 << BLIND_SIGNING_WARN)) {
                predefinedTipBoxText
                    = "No threat detected by Transaction Check but blind signing required.";
            }
            else {
                predefinedTipBoxText = "No threat detected by Transaction Check.";
            }
        }
        else if (reviewWithWarnCtx.warning->predefinedSet & (1 << BLIND_SIGNING_WARN)) {
            predefinedTipBoxText = "Blind signing required.";
        }
    }

    if ((tipBox != NULL) || (predefinedTipBoxText != NULL)) {
        // do not display "Swipe to review" if a tip-box is displayed
        STARTING_CONTENT.content.extendedCenter.contentCenter.subText = NULL;
        if (predefinedTipBoxText != NULL) {
            genericContext.validWarningCtx                      = true;
            STARTING_CONTENT.content.extendedCenter.tipBox.icon = NULL;
            STARTING_CONTENT.content.extendedCenter.tipBox.text = predefinedTipBoxText;
        }
        else {
            STARTING_CONTENT.content.extendedCenter.tipBox.icon = tipBox->icon;
            STARTING_CONTENT.content.extendedCenter.tipBox.text = tipBox->text;
        }
        STARTING_CONTENT.content.extendedCenter.tipBox.token  = TIP_BOX_TOKEN;
        STARTING_CONTENT.content.extendedCenter.tipBox.tuneId = TUNE_TAP_CASUAL;
    }
}

// function to factorize code for all simple reviews
static void useCaseReview(nbgl_operationType_t              operationType,
                          const nbgl_contentTagValueList_t *tagValueList,
                          const nbgl_icon_details_t        *icon,
                          const char                       *reviewTitle,
                          const char                       *reviewSubTitle,
                          const char                       *finishTitle,
                          const nbgl_tipBox_t              *tipBox,
                          nbgl_choiceCallback_t             choiceCallback,
                          bool                              isLight,
                          bool                              playNotifSound)
{
    // an empty list would give a page without content, preventing to reach the approval page
    if ((tagValueList == NULL) || (tagValueList->nbPairs == 0)
        || !isTagValueListValid(tagValueList)) {
        if (choiceCallback != NULL) {
            choiceCallback(false);
        }
        return;
    }
    bundleNavContext.review.operationType  = operationType;
    bundleNavContext.review.choiceCallback = choiceCallback;

    // memorize context
    onChoice  = bundleNavReviewChoice;
    navType   = GENERIC_NAV;
    pageTitle = NULL;

    genericContext.genericContents.contentsList = localContentsList;
    genericContext.genericContents.nbContents   = 3;
    memset(localContentsList, 0, 3 * sizeof(nbgl_content_t));

    // First a centered info
    STARTING_CONTENT.type = EXTENDED_CENTER;
    prepareReviewFirstPage(
        &STARTING_CONTENT.content.extendedCenter.contentCenter, icon, reviewTitle, reviewSubTitle);

    // Prepare un tipbox if needed
    initWarningTipBox(tipBox);

    // Then the tag/value pairs
    localContentsList[1].type = TAG_VALUE_LIST;
    memcpy(&localContentsList[1].content.tagValueList,
           tagValueList,
           sizeof(nbgl_contentTagValueList_t));
    localContentsList[1].contentActionCallback = tagValueList->actionCallback;

    // The last page
    if (isLight) {
        localContentsList[2].type = INFO_BUTTON;
        prepareReviewLightLastPage(
            operationType, &localContentsList[2].content.infoButton, icon, finishTitle);
    }
    else {
        localContentsList[2].type = INFO_LONG_PRESS;
        prepareReviewLastPage(
            operationType, &localContentsList[2].content.infoLongPress, icon, finishTitle);
    }

    // compute number of pages & fill navigation structure
    uint8_t nbPages = getNbPagesForGenericContents(
        &genericContext.genericContents, 0, (operationType & SKIPPABLE_OPERATION));
    prepareNavInfo(true, nbPages, getRejectReviewText(operationType));

    // Play notification sound if required
    if (playNotifSound) {
#ifdef HAVE_PIEZO_SOUND
        os_io_seph_cmd_piezo_play_tune(TUNE_LOOK_AT_ME);
#endif  // HAVE_PIEZO_SOUND
    }

    displayGenericContextPage(0, true);
}

// function to factorize code for all streaming reviews
static void useCaseReviewStreamingStart(nbgl_operationType_t       operationType,
                                        const nbgl_icon_details_t *icon,
                                        const char                *reviewTitle,
                                        const char                *reviewSubTitle,
                                        nbgl_choiceCallback_t      choiceCallback,
                                        bool                       playNotifSound)
{
    bundleNavContext.reviewStreaming.operationType  = operationType;
    bundleNavContext.reviewStreaming.choiceCallback = choiceCallback;
    bundleNavContext.reviewStreaming.icon           = icon;

    // memorize context
    onChoice  = bundleNavReviewStreamingChoice;
    navType   = STREAMING_NAV;
    pageTitle = NULL;

    genericContext.genericContents.contentsList = localContentsList;
    genericContext.genericContents.nbContents   = 1;
    memset(localContentsList, 0, 1 * sizeof(nbgl_content_t));

    // First a centered info
    STARTING_CONTENT.type = EXTENDED_CENTER;
    prepareReviewFirstPage(
        &STARTING_CONTENT.content.extendedCenter.contentCenter, icon, reviewTitle, reviewSubTitle);

    // Prepare un tipbox if needed
    initWarningTipBox(NULL);

    // compute number of pages & fill navigation structure
    bundleNavContext.reviewStreaming.stepPageNb = getNbPagesForGenericContents(
        &genericContext.genericContents, 0, (operationType & SKIPPABLE_OPERATION));
    prepareNavInfo(true, NBGL_NO_PROGRESS_INDICATOR, getRejectReviewText(operationType));
    // no back button on first page
    navInfo.navWithButtons.backButton = false;

    // Play notification sound if required
    if (playNotifSound) {
#ifdef HAVE_PIEZO_SOUND
        os_io_seph_cmd_piezo_play_tune(TUNE_LOOK_AT_ME);
#endif  // HAVE_PIEZO_SOUND
    }

    displayGenericContextPage(0, true);
}

/**
 * @brief draws the extended version of home page of an app (page on which we land when launching it
 * from dashboard)
 * @note it enables to use an action button (black on Stax, white on Flex)
 *
 * @param appName app name
 * @param appIcon app icon
 * @param tagline text under app name (if NULL, it will be "This app enables signing transactions on
 * the <appName> network.")
 * @param withSettings if true, use a "settings" (wheel) icon in bottom button, otherwise a "info"
 * (i)
 * @param homeAction if not NULL, structure used for an action button (on top of "Quit
 * App" button/footer)
 * @param topRightCallback callback called when top-right button is touched
 * @param quitCallback callback called when quit button is touched
 */
static void useCaseHomeExt(const char                *appName,
                           const nbgl_icon_details_t *appIcon,
                           const char                *tagline,
                           bool                       withSettings,
                           nbgl_homeAction_t         *homeAction,
                           nbgl_callback_t            topRightCallback,
                           nbgl_callback_t            quitCallback)
{
    nbgl_pageInfoDescription_t info = {.centeredInfo.icon    = appIcon,
                                       .centeredInfo.text1   = appName,
                                       .centeredInfo.text3   = NULL,
                                       .centeredInfo.style   = LARGE_CASE_INFO,
                                       .centeredInfo.offsetY = 0,
                                       .footerText           = NULL,
                                       .bottomButtonStyle    = QUIT_APP_TEXT,
                                       .tapActionText        = NULL,
                                       .topRightStyle = withSettings ? SETTINGS_ICON : INFO_ICON,
                                       .topRightToken = CONTINUE_TOKEN,
                                       .tuneId        = TUNE_TAP_CASUAL};
    reset_callbacks_and_context();

    if ((homeAction->text != NULL) || (homeAction->icon != NULL)) {
        // trick to use ACTION_BUTTON_TOKEN for action and quit, with index used to distinguish
        info.bottomButtonsToken = ACTION_BUTTON_TOKEN;
        onAction                = homeAction->callback;
        info.actionButtonText   = homeAction->text;
        info.actionButtonIcon   = homeAction->icon;
        info.actionButtonStyle
            = (homeAction->style == STRONG_HOME_ACTION) ? BLACK_BACKGROUND : WHITE_BACKGROUND;
    }
    else {
        info.bottomButtonsToken = QUIT_TOKEN;
        onAction                = NULL;
        info.actionButtonText   = NULL;
        info.actionButtonIcon   = NULL;
    }
    if (tagline == NULL) {
        if (strlen(appName) > MAX_APP_NAME_FOR_SDK_TAGLINE) {
            snprintf(tmpString,
                     APP_DESCRIPTION_MAX_LEN,
                     "This app enables signing\ntransactions on its network.");
        }
        else {
            snprintf(tmpString,
                     APP_DESCRIPTION_MAX_LEN,
                     "%s %s\n%s",
                     TAGLINE_PART1,
                     appName,
                     TAGLINE_PART2);
        }

        // If there is more than 3 lines, it means the appName was split, so we put it on the next
        // line
        if (nbgl_getTextNbLinesInWidth(SMALL_REGULAR_FONT, tmpString, AVAILABLE_WIDTH, false) > 3) {
            snprintf(tmpString,
                     APP_DESCRIPTION_MAX_LEN,
                     "%s\n%s %s",
                     TAGLINE_PART1,
                     appName,
                     TAGLINE_PART2);
        }
        info.centeredInfo.text2 = tmpString;
    }
    else {
        info.centeredInfo.text2 = tagline;
    }

    onContinue = topRightCallback;
    onQuit     = quitCallback;

    pageContext = nbgl_pageDrawInfo(&pageCallback, NULL, &info);
    nbgl_refreshSpecial(FULL_COLOR_CLEAN_REFRESH);
}

/**
 * @brief Draws a flow of pages to view details on a given tag/value pair that doesn't fit in a
 * single page
 *
 * @param tag tag name (in gray)
 * @param value full value string, that will be split in multiple pages
 * @param wrapping if set to true, value text is wrapped on ' ' characters
 */
static void displayDetails(const char *tag, const char *value, bool wrapping)
{
    memset(&detailsContext, 0, sizeof(detailsContext));

    // initialize context
    detailsContext.tag         = tag;
    detailsContext.value       = value;
    detailsContext.currentPage = 0;
    detailsContext.wrapping    = wrapping;
    // count the pages with exactly the same split as the one used to display them
    uint16_t nbPages = getNbDetailsPages(value, wrapping);
    if (nbPages > UINT8_MAX) {
        // such a value is rejected when starting the review (see isDetailsValueDisplayable()), but
        // its end would never be reachable, so nothing must be drawn from it anyway
        LOG_WARN(USE_CASE_LOGGER, "displayDetails(): too many pages to display the value\n");
        return;
    }
    detailsContext.nbPages = nbPages;

    displayDetailsPage(0, true);
}

// function used to display the modal containing alias tag-value pairs
static void displayTagValueListModal(const nbgl_contentTagValueList_t *tagValues)
{
    uint8_t nbElements = 0;
    uint8_t nbElementsInPage;
    uint8_t elemIdx = 0;

    // such a list is rejected when starting the review (see isAliasDetailsValid()), but
    // nothing must be drawn from it anyway
    if ((tagValues == NULL) || (tagValues->nbPairs == 0)) {
        LOG_WARN(USE_CASE_LOGGER, "displayTagValueListModal(): no tag/value list to display\n");
        return;
    }

    // initialize context
    memset(&detailsContext, 0, sizeof(detailsContext));
    nbElements = tagValues->nbPairs;

    // count the pages, without any limit: as every page contains at least one pair (see
    // getNbTagValuesInDetailsPage()), there are at most nbPairs (<= 255) pages, so all pairs are
    // always reachable
    while (nbElements > 0) {
        nbElementsInPage = getNbTagValuesInDetailsPage(nbElements, tagValues, elemIdx);

        elemIdx += nbElementsInPage;
        nbElements -= nbElementsInPage;
        detailsContext.nbPages++;
    }

    displayTagValueListModalPage(0, true);
}

// returns true if the given warning contains nothing to display, so that a simple review can be
// used. Every field leading to a warning page (info, prelude) or button must be checked
static bool isWarningEmpty(const nbgl_warning_t *warning)
{
    return (warning == NULL)
           || ((warning->predefinedSet == 0) && (warning->info == NULL)
               && (warning->introDetails == NULL) && (warning->reviewDetails == NULL)
               && (warning->prelude == NULL));
}

// Gated signing is a stricter flavor of blind signing: it must go through the whole blind signing
// warning flow (initial warning page with explicit risk acceptance, security report, tip-box...).
// If the caller only set GATED_SIGNING_WARN, use a local copy with BLIND_SIGNING_WARN also set,
// so that no warning page or report entry is silently skipped.
static const nbgl_warning_t *normalizeWarning(const nbgl_warning_t *warning)
{
    if ((warning == NULL) || ((warning->predefinedSet & (1 << GATED_SIGNING_WARN)) == 0)
        || (warning->predefinedSet & (1 << BLIND_SIGNING_WARN))) {
        return warning;
    }
    memcpy(&normalizedWarning, warning, sizeof(normalizedWarning));
    normalizedWarning.predefinedSet |= (1 << BLIND_SIGNING_WARN);
    return &normalizedWarning;
}

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

/**
 * @brief computes the number of tag/values pairs displayable in a page, with the given list of
 * tag/value pairs
 *
 * @param nbPairs number of tag/value pairs to use in \b tagValueList
 * @param tagValueList list of tag/value pairs
 * @param startIndex first index to consider in \b tagValueList (relative to the startIndex of
 *        \b tagValueList when its pairs are retrieved with its callback)
 * @param requireSpecificDisplay (output) set to true if the tag/value needs a specific display:
 *        - centeredInfo flag is enabled
 *        - the tag/value doesn't fit in a page
 * @return the number of tag/value pairs fitting in a page
 */
uint8_t nbgl_useCaseGetNbTagValuesInPage(uint8_t                           nbPairs,
                                         const nbgl_contentTagValueList_t *tagValueList,
                                         uint8_t                           startIndex,
                                         bool                             *requireSpecificDisplay)
{
    return getNbTagValuesInPage(
        nbPairs, tagValueList, startIndex, false, false, false, false, requireSpecificDisplay);
}

/**
 * @brief computes the number of infos displayable in a page, with the given list of
 * infos
 *
 * @param nbInfos number of infos to use in \b infosList
 * @param infosList list of infos
 * @param startIndex first index to consider in \b infosList
 * @return the number of infos fitting in a page
 */
static uint8_t getNbInfosInPage(uint8_t                       nbInfos,
                                const nbgl_contentInfoList_t *infosList,
                                uint8_t                       startIndex,
                                bool                          withNav)
{
    uint8_t            nbInfosInPage  = 0;
    uint16_t           currentHeight  = 0;
    uint16_t           previousHeight = 0;
    uint16_t           navHeight      = withNav ? SIMPLE_FOOTER_HEIGHT : 0;
    const char *const *infoContents   = PIC(infosList->infoContents);

    while (nbInfosInPage < nbInfos) {
        // The type string must be a 1 liner and its height is LIST_ITEM_MIN_TEXT_HEIGHT
        currentHeight
            += LIST_ITEM_MIN_TEXT_HEIGHT + 2 * LIST_ITEM_PRE_HEADING + LIST_ITEM_HEADING_SUB_TEXT;

        // content height
        currentHeight += nbgl_getTextHeightInWidth(SMALL_REGULAR_FONT,
                                                   PIC(infoContents[startIndex + nbInfosInPage]),
                                                   AVAILABLE_WIDTH,
                                                   true);
        // if height is over the limit
        if (currentHeight >= (INFOS_AREA_HEIGHT - navHeight)) {
            // if there was no nav, now there will be, so it can be necessary to remove the last
            // item
            if (!withNav && (previousHeight >= (INFOS_AREA_HEIGHT - SIMPLE_FOOTER_HEIGHT))) {
                nbInfosInPage--;
            }
            break;
        }
        previousHeight = currentHeight;
        nbInfosInPage++;
    }
    // never return 0, otherwise the pagination loop in getNbPagesForContent would spin forever:
    // a lone info too tall to fit in a page must still occupy this page
    if ((nbInfosInPage == 0) && (nbInfos > 0)) {
        nbInfosInPage = 1;
    }
    return nbInfosInPage;
}

/**
 * @brief computes the number of switches displayable in a page, with the given list of
 * switches
 *
 * @param nbSwitches number of switches to use in \b switchesList
 * @param switchesList list of switches
 * @param startIndex first index to consider in \b switchesList
 * @return the number of switches fitting in a page
 */
static uint8_t getNbSwitchesInPage(uint8_t                           nbSwitches,
                                   const nbgl_contentSwitchesList_t *switchesList,
                                   uint8_t                           startIndex,
                                   bool                              withNav)
{
    uint8_t               nbSwitchesInPage = 0;
    uint16_t              currentHeight    = 0;
    uint16_t              previousHeight   = 0;
    uint16_t              navHeight        = withNav ? SIMPLE_FOOTER_HEIGHT : 0;
    nbgl_contentSwitch_t *switchArray      = (nbgl_contentSwitch_t *) PIC(switchesList->switches);

    while (nbSwitchesInPage < nbSwitches) {
        nbgl_contentSwitch_t *curSwitch = &switchArray[startIndex + nbSwitchesInPage];
        // The text string is either a 1 liner and its height is LIST_ITEM_MIN_TEXT_HEIGHT
        // or we use its height directly
        uint16_t textHeight = MAX(
            LIST_ITEM_MIN_TEXT_HEIGHT,
            nbgl_getTextHeightInWidth(SMALL_BOLD_FONT, curSwitch->text, AVAILABLE_WIDTH, true));
        currentHeight += textHeight + 2 * LIST_ITEM_PRE_HEADING;

        if (curSwitch->subText) {
            currentHeight += LIST_ITEM_HEADING_SUB_TEXT;

            // sub-text height
            currentHeight += nbgl_getTextHeightInWidth(
                SMALL_REGULAR_FONT, curSwitch->subText, AVAILABLE_WIDTH, true);
        }
        // if height is over the limit
        if (currentHeight >= (INFOS_AREA_HEIGHT - navHeight)) {
            break;
        }
        previousHeight = currentHeight;
        nbSwitchesInPage++;
    }
    // if there was no nav, now there will be, so it can be necessary to remove the last
    // item
    if (!withNav && (previousHeight >= (INFOS_AREA_HEIGHT - SIMPLE_FOOTER_HEIGHT))) {
        nbSwitchesInPage--;
    }
    // never return 0, otherwise the pagination loop in getNbPagesForContent would spin forever:
    // a lone switch too tall to fit in a page must still occupy this page
    if ((nbSwitchesInPage == 0) && (nbSwitches > 0)) {
        nbSwitchesInPage = 1;
    }
    return nbSwitchesInPage;
}

/**
 * @brief computes the number of bars displayable in a page, with the given list of
 * bars
 *
 * @param nbBars number of bars to use in \b barsList
 * @param barsList list of bars
 * @param startIndex first index to consider in \b barsList
 * @return the number of bars fitting in a page
 */
static uint8_t getNbBarsInPage(uint8_t                       nbBars,
                               const nbgl_contentBarsList_t *barsList,
                               uint8_t                       startIndex,
                               bool                          withNav)
{
    uint8_t  nbBarsInPage   = 0;
    uint16_t currentHeight  = 0;
    uint16_t previousHeight = 0;
    uint16_t navHeight      = withNav ? SIMPLE_FOOTER_HEIGHT : 0;

    UNUSED(barsList);
    UNUSED(startIndex);

    while (nbBarsInPage < nbBars) {
        currentHeight += LIST_ITEM_MIN_TEXT_HEIGHT + 2 * LIST_ITEM_PRE_HEADING;
        // if height is over the limit
        if (currentHeight >= (INFOS_AREA_HEIGHT - navHeight)) {
            break;
        }
        previousHeight = currentHeight;
        nbBarsInPage++;
    }
    // if there was no nav, now there may will be, so it can be necessary to remove the last
    // item
    if (!withNav && (previousHeight >= (INFOS_AREA_HEIGHT - SIMPLE_FOOTER_HEIGHT))) {
        nbBarsInPage--;
    }
    return nbBarsInPage;
}

/**
 * @brief computes the number of radio choices displayable in a page, with the given list of
 * choices
 *
 * @note this number is the same for every page, so it can be used to convert the page-relative
 * index received in the callback of a paginated @ref CHOICES_LIST into an index in the whole list
 * (see @ref nbgl_contentRadioChoice_t)
 *
 * @param nbChoices number of radio choices to use in \b choicesList
 * @param choicesList list of choices
 * @param startIndex first index to consider in \b choicesList
 * @return the number of radio choices fitting in a page
 */
uint8_t nbgl_useCaseGetNbChoicesInPage(uint8_t                          nbChoices,
                                       const nbgl_contentRadioChoice_t *choicesList,
                                       uint8_t                          startIndex,
                                       bool                             withNav)
{
    uint8_t  nbChoicesInPage = 0;
    uint16_t currentHeight   = 0;
    uint16_t previousHeight  = 0;
    uint16_t navHeight       = withNav ? SIMPLE_FOOTER_HEIGHT : 0;

    UNUSED(choicesList);
    UNUSED(startIndex);

    while (nbChoicesInPage < nbChoices) {
        currentHeight += LIST_ITEM_MIN_TEXT_HEIGHT + 2 * LIST_ITEM_PRE_HEADING;
        // if height is over the limit
        if (currentHeight >= (INFOS_AREA_HEIGHT - navHeight)) {
            // if there was no nav, now there will be, so it can be necessary to remove the last
            // item
            if (!withNav && (previousHeight >= (INFOS_AREA_HEIGHT - SIMPLE_FOOTER_HEIGHT))) {
                nbChoicesInPage--;
            }
            break;
        }
        previousHeight = currentHeight;
        nbChoicesInPage++;
    }
    return nbChoicesInPage;
}

/**
 * @deprecated
 * See #nbgl_useCaseHomeAndSettings
 */
void nbgl_useCaseHome(const char                *appName,
                      const nbgl_icon_details_t *appIcon,
                      const char                *tagline,
                      bool                       withSettings,
                      nbgl_callback_t            topRightCallback,
                      nbgl_callback_t            quitCallback)
{
    nbgl_homeAction_t homeAction = {0};
    useCaseHomeExt(
        appName, appIcon, tagline, withSettings, &homeAction, topRightCallback, quitCallback);
}

/**
 * @brief Initiates the drawing a set of pages of generic content, with a touchable header (usually
 * to go back or to an upper level) For each page (including the first one), the given 'navCallback'
 * will be called to get the content. Only 'type' and union has to be set in this content.
 *
 * @param title string to set in touchable title (header)
 * @param initPage page on which to start [0->(nbPages-1)]
 * @param nbPages number of pages
 * @param quitCallback callback called title is pressed
 * @param navCallback callback called when navigation arrows are pressed
 * @param controlsCallback callback called when any controls in the settings (radios, switches) is
 * called (the tokens must be >= @ref FIRST_USER_TOKEN)
 */
void nbgl_useCaseNavigableContent(const char                *title,
                                  uint8_t                    initPage,
                                  uint8_t                    nbPages,
                                  nbgl_callback_t            quitCallback,
                                  nbgl_navCallback_t         navCallback,
                                  nbgl_layoutTouchCallback_t controlsCallback)
{
    reset_callbacks_and_context();

    // memorize context
    onQuit     = quitCallback;
    onNav      = navCallback;
    onControls = controlsCallback;
    pageTitle  = title;
    navType    = SETTINGS_NAV;

    // fill navigation structure
    prepareNavInfo(false, nbPages, NULL);

    displaySettingsPage(initPage, true);
}

/**
 * @deprecated
 * See #nbgl_useCaseHomeAndSettings if used in a 'Settings' context, or nbgl_useCaseNavigableContent
 * otherwise
 */
void nbgl_useCaseSettings(const char                *title,
                          uint8_t                    initPage,
                          uint8_t                    nbPages,
                          bool                       touchable,
                          nbgl_callback_t            quitCallback,
                          nbgl_navCallback_t         navCallback,
                          nbgl_layoutTouchCallback_t controlsCallback)
{
    UNUSED(touchable);
    nbgl_useCaseNavigableContent(
        title, initPage, nbPages, quitCallback, navCallback, controlsCallback);
}

/**
 * @brief Draws the settings pages of an app with automatic pagination depending on content
 *        to be displayed that is passed through settingContents and infosList
 *
 * @param appName string to use as title
 * @param initPage page on which to start, can be != 0 if you want to display a specific page
 * after a setting confirmation change or something. Then the value should be taken from the
 * nbgl_contentActionCallback_t callback call.
 * @param settingContents contents to be displayed
 * @param infosList infos to be displayed (version, license, developer, ...)
 * @param quitCallback callback called when quit button (or title) is pressed
 */
void nbgl_useCaseGenericSettings(const char                   *appName,
                                 uint8_t                       initPage,
                                 const nbgl_genericContents_t *settingContents,
                                 const nbgl_contentInfoList_t *infosList,
                                 nbgl_callback_t               quitCallback)
{
    reset_callbacks_and_context();

    // memorize context
    onQuit    = quitCallback;
    pageTitle = appName;
    navType   = GENERIC_NAV;

    if (settingContents != NULL) {
        memcpy(&genericContext.genericContents, settingContents, sizeof(nbgl_genericContents_t));
    }
    if (infosList != NULL) {
        genericContext.hasFinishingContent = true;
        memset(&FINISHING_CONTENT, 0, sizeof(nbgl_content_t));
        FINISHING_CONTENT.type = INFOS_LIST;
        memcpy(&FINISHING_CONTENT.content, infosList, sizeof(nbgl_content_u));
    }

    // fill navigation structure
    uint8_t nbPages = getNbPagesForGenericContents(&genericContext.genericContents, 0, false);
    if (infosList != NULL) {
        nbPages += getNbPagesForContent(&FINISHING_CONTENT, nbPages, true, false);
    }

    prepareNavInfo(false, nbPages, NULL);

    displayGenericContextPage(initPage, true);
}

/**
 * @brief Draws a set of pages with automatic pagination depending on content
 *        to be displayed that is passed through contents.
 *
 * @param title string to use as title
 * @param initPage page on which to start, can be != 0 if you want to display a specific page
 * after a confirmation change or something. Then the value should be taken from the
 * nbgl_contentActionCallback_t callback call.
 * @param contents contents to be displayed
 * @param quitCallback callback called when quit button (or title) is pressed
 */
void nbgl_useCaseGenericConfiguration(const char                   *title,
                                      uint8_t                       initPage,
                                      const nbgl_genericContents_t *contents,
                                      nbgl_callback_t               quitCallback)
{
    nbgl_useCaseGenericSettings(title, initPage, contents, NULL, quitCallback);
}

/**
 * @brief Draws the extended version of home page of an app (page on which we land when launching it
 *        from dashboard) with automatic support of setting display.
 * @note it enables to use an action button (black on Stax, white on Flex)
 *
 * @param appName app name
 * @param appIcon app icon
 * @param tagline text under app name (if NULL, it will be "This app enables signing transactions on
 * the <appName> network.")
 * @param initSettingPage if not INIT_HOME_PAGE, start directly the corresponding setting page
 * @param settingContents setting contents to be displayed
 * @param infosList infos to be displayed (version, license, developer, ...)
 * @param action if not NULL, info used for an action button (on top of "Quit
 * App" button/footer)
 * @param quitCallback callback called when quit button is touched
 *
 * @note With NBGL_NO_HOME (Apollo), there is no Home page: an empty page is displayed instead,
 * and the given content is memorized for @ref nbgl_useCaseShowInfoAndSettings. If
 * initSettingPage is not INIT_HOME_PAGE, the corresponding setting page is still displayed (to
 * come back to settings after a setting confirmation), and quitting it leads to the empty page.
 */
void nbgl_useCaseHomeAndSettings(
    const char                *appName,
    const nbgl_icon_details_t *appIcon,
    const char                *tagline,
    const uint8_t
        initSettingPage,  // if not INIT_HOME_PAGE, start directly the corresponding setting page
    const nbgl_genericContents_t *settingContents,
    const nbgl_contentInfoList_t *infosList,
    const nbgl_homeAction_t      *action,  // Set to NULL if no additional action
    nbgl_callback_t               quitCallback)
{
    nbgl_homeAndSettingsContext_t *context = &bundleNavContext.homeAndSettings;

    reset_callbacks_and_context();

    context->appName         = appName;
    context->appIcon         = appIcon;
    context->tagline         = tagline;
    context->settingContents = settingContents;
    context->infosList       = infosList;
    if (action != NULL) {
        memcpy(&context->homeAction, action, sizeof(nbgl_homeAction_t));
    }
    else {
        memset(&context->homeAction, 0, sizeof(nbgl_homeAction_t));
    }
    context->quitCallback = quitCallback;

    if (initSettingPage != INIT_HOME_PAGE) {
        bundleNavStartSettingsAtPage(initSettingPage);
    }
    else {
#ifdef NBGL_NO_HOME
        // no Home page: the content is kept for the Info & Settings request
        bundleNavStartIdle();
#else   // NBGL_NO_HOME
        bundleNavStartHome();
#endif  // NBGL_NO_HOME
    }
}

/**
 * @brief Displays the Info & Settings pages of the app, with the content given to the last
 * @ref nbgl_useCaseHomeAndSettings call. Quitting them leads back to the Home page (or to the
 * empty page with NBGL_NO_HOME).
 * @note Only possible when the app is idle (Home page, or empty page with NBGL_NO_HOME,
 * displayed), so that no other flow (review, status, modal...) is interrupted.
 *
 * @param initPage page to start with (0 for the first setting page)
 * @return true if displayed, false if the app is not idle or has neither settings nor infos
 */
bool nbgl_useCaseShowInfoAndSettings(uint8_t initPage)
{
    if ((genericContext.type != USE_CASE_IDLE) || (modalPageContext != NULL)
        || (bundleNavContext.homeAndSettings.appName == NULL)
        || ((bundleNavContext.homeAndSettings.settingContents == NULL)
            && (bundleNavContext.homeAndSettings.infosList == NULL))) {
        return false;
    }
    bundleNavStartSettingsAtPage(initPage);
    return true;
}

/**
 * @brief Draws a transient (3s) status page, either of success or failure, with the given message
 *
 * @param message string to set in middle of page (Upper case for success)
 * @param isSuccess if true, message is drawn in a Ledger style (with corners)
 * @param quitCallback callback called when quit timer times out or status is manually dismissed
 */
void nbgl_useCaseStatus(const char *message, bool isSuccess, nbgl_callback_t quitCallback)
{
    nbgl_useCaseStatusWithDescription(message, NULL, isSuccess, quitCallback);
}

/**
 * @brief Draws a transient (3s) status page, either of success or failure, with the given message
 * and a description under it, in a smaller font
 *
 * @param message string to set in middle of page (Upper case for success)
 * @param description string to set under message, in a smaller font (can be NULL)
 * @param isSuccess if true, message is drawn in a Ledger style (with corners)
 * @param quitCallback callback called when quit timer times out or status is manually dismissed
 */
void nbgl_useCaseStatusWithDescription(const char     *message,
                                       const char     *description,
                                       bool            isSuccess,
                                       nbgl_callback_t quitCallback)
{
    nbgl_screenTickerConfiguration_t ticker = {.tickerCallback  = &tickerCallback,
                                               .tickerIntervale = 0,  // not periodic
                                               .tickerValue     = STATUS_SCREEN_DURATION};
    nbgl_pageInfoDescription_t       info   = {0};

    reset_callbacks_and_context();

    onQuit = quitCallback;
    if (isSuccess) {
#ifdef HAVE_PIEZO_SOUND
        os_io_seph_cmd_piezo_play_tune(TUNE_LEDGER_MOMENT);
#endif  // HAVE_PIEZO_SOUND
    }
    info.centeredInfo.icon  = isSuccess ? &CHECK_CIRCLE_ICON : &DENIED_CIRCLE_ICON;
    info.centeredInfo.style = LARGE_CASE_INFO;
    info.centeredInfo.text1 = message;
    info.centeredInfo.text2 = description;
    info.tapActionText      = "";
    info.tapActionToken     = QUIT_TOKEN;
    info.tuneId             = TUNE_TAP_CASUAL;
    pageContext             = nbgl_pageDrawInfo(&pageCallback, &ticker, &info);
    nbgl_refreshSpecial(FULL_COLOR_PARTIAL_REFRESH);
}

/**
 * @brief Draws a transient (3s) status page for the reviewStatusType
 *
 * @param reviewStatusType type of status to display
 * @param quitCallback callback called when quit timer times out or status is manually dismissed
 */
void nbgl_useCaseReviewStatus(nbgl_reviewStatusType_t reviewStatusType,
                              nbgl_callback_t         quitCallback)
{
    const char *msg;
    bool        isSuccess;
    switch (reviewStatusType) {
        case STATUS_TYPE_OPERATION_SIGNED:
            msg       = "Operation signed";
            isSuccess = true;
            break;
        case STATUS_TYPE_OPERATION_REJECTED:
            msg       = "Operation rejected";
            isSuccess = false;
            break;
        case STATUS_TYPE_TRANSACTION_SIGNED:
            msg       = "Transaction signed";
            isSuccess = true;
            break;
        case STATUS_TYPE_TRANSACTION_REJECTED:
            msg       = "Transaction rejected";
            isSuccess = false;
            break;
        case STATUS_TYPE_MESSAGE_SIGNED:
            msg       = "Message signed";
            isSuccess = true;
            break;
        case STATUS_TYPE_MESSAGE_REJECTED:
            msg       = "Message rejected";
            isSuccess = false;
            break;
        case STATUS_TYPE_ADDRESS_VERIFIED:
            msg       = "Address verified";
            isSuccess = true;
            break;
        case STATUS_TYPE_ADDRESS_REJECTED:
            msg       = "Address verification\ncancelled";
            isSuccess = false;
            break;
        default:
            return;
    }
    nbgl_useCaseStatus(msg, isSuccess, quitCallback);
}

/**
 * @brief Draws a generic choice page, described in a centered info (with configurable icon), thanks
 * to a button and a footer at the bottom of the page. The given callback is called with true as
 * argument if the button is touched, false if footer is touched
 *
 * @param icon icon to set in center of page
 * @param message string to set in center of page (32px)
 * @param subMessage string to set under message (24px) (can be NULL)
 * @param confirmText string to set in button, to confirm (cannot be NULL)
 * @param cancelText string to set in footer, to reject (cannot be NULL)
 * @param callback callback called when button or footer is touched
 */
void nbgl_useCaseChoice(const nbgl_icon_details_t *icon,
                        const char                *message,
                        const char                *subMessage,
                        const char                *confirmText,
                        const char                *cancelText,
                        nbgl_choiceCallback_t      callback)
{
    nbgl_pageConfirmationDescription_t info = {0};
    // check params
    if ((confirmText == NULL) || (cancelText == NULL)) {
        LOG_WARN(USE_CASE_LOGGER, "nbgl_useCaseChoice(): confirmText or cancelText is NULL\n");
        return;
    }
    reset_callbacks_and_context();

    info.cancelText         = cancelText;
    info.centeredInfo.text1 = message;
    info.centeredInfo.text2 = subMessage;
    info.centeredInfo.style = LARGE_CASE_INFO;
    info.centeredInfo.icon  = icon;
    info.confirmationText   = confirmText;
    info.confirmationToken  = CHOICE_TOKEN;
    info.cancelToken        = CHOICE_TOKEN;
    info.tuneId             = TUNE_TAP_CASUAL;

    onChoice    = callback;
    pageContext = nbgl_pageDrawConfirmation(&pageCallback, &info);
    nbgl_refreshSpecial(FULL_COLOR_PARTIAL_REFRESH);
}

/**
 * @brief Draws a generic choice page, described in a centered info (with configurable icon), thanks
 * to a button and a footer at the bottom of the page. The given callback is called with true as
 * argument if the button is touched, false if footer is touched
 * Compared to @ref nbgl_useCaseChoice, it also adds a top-right button to access details
 *
 * @param icon icon to set in center of page
 * @param message string to set in center of page (32px)
 * @param subMessage string to set under message (24px) (can be NULL)
 * @param confirmText string to set in button, to confirm (cannot be NULL)
 * @param cancelText string to set in footer, to reject (cannot be NULL)
 * @param details details to be displayed when pressing top-right button
 * @param callback callback called when button or footer is touched
 */
void nbgl_useCaseChoiceWithDetails(const nbgl_icon_details_t *icon,
                                   const char                *message,
                                   const char                *subMessage,
                                   const char                *confirmText,
                                   const char                *cancelText,
                                   nbgl_genericDetails_t     *details,
                                   nbgl_choiceCallback_t      callback)
{
    nbgl_useCaseAdvancedChoiceWithDetails(icon,
                                          (details != NULL) ? &SEARCH_ICON : NULL,
                                          message,
                                          subMessage,
                                          NULL,
                                          confirmText,
                                          cancelText,
                                          details,
                                          callback);
}

/**
 * @brief Variant of @ref nbgl_useCaseChoiceWithDetails with three content lines and a
 *        configurable top-right icon.
 *
 * Displays a centered-info page with:
 *  - @p centerIcon  — icon in the center of the page
 *  - @p title        — bold black text (first line)
 *  - @p message      — regular black text (second line, can be NULL)
 *  - @p subMessage   — gray text (third line, can be NULL)
 *  - @p headerIcon  — icon for the top-right button that opens the @p details modal (can be NULL)
 *  - Confirm / Cancel buttons at the bottom
 *
 * @param centerIcon  icon to set in center of page (can be NULL)
 * @param headerIcon  icon for the top-right details button (can be NULL — no button shown)
 * @param title        bold black string displayed first (can be NULL)
 * @param message      regular black string displayed under title (can be NULL)
 * @param subMessage   gray string displayed under message (can be NULL)
 * @param confirmText  string to set in button, to confirm (cannot be NULL)
 * @param cancelText   string to set in footer, to reject (cannot be NULL)
 * @param details      details to be displayed when pressing top-right button (can be NULL)
 * @param callback     callback called when button or footer is touched
 */
void nbgl_useCaseAdvancedChoiceWithDetails(const nbgl_icon_details_t *centerIcon,
                                           const nbgl_icon_details_t *headerIcon,
                                           const char                *title,
                                           const char                *message,
                                           const char                *subMessage,
                                           const char                *confirmText,
                                           const char                *cancelText,
                                           nbgl_warningDetails_t     *details,
                                           nbgl_choiceCallback_t      callback)
{
    // clang-format off
    nbgl_layoutDescription_t   layoutDescription = {0};
    nbgl_layoutChoiceButtons_t buttonsInfo       = {.bottomText = cancelText,
                                                    .token      = CHOICE_TOKEN,
                                                    .topText    = confirmText,
                                                    .style      = ROUNDED_AND_FOOTER_STYLE,
                                                    .tuneId     = TUNE_TAP_CASUAL};
    nbgl_contentCenter_t       centeredInfo      = {0};
    nbgl_layoutHeader_t        headerDesc        = {.type              = HEADER_EMPTY,
                                                    .emptySpace.height = MEDIUM_CENTERING_HEADER};
    // clang-format on

    if ((confirmText == NULL) || (cancelText == NULL)) {
        LOG_WARN(USE_CASE_LOGGER,
                 "nbgl_useCaseAdvancedChoiceWithDetails(): confirmText or cancelText is NULL\n");
        return;
    }

    reset_callbacks_and_context();

#ifdef HAVE_PIEZO_SOUND
    os_io_seph_cmd_piezo_play_tune(TUNE_LOOK_AT_ME);
#endif  // HAVE_PIEZO_SOUND

    onChoice                           = callback;
    layoutDescription.withLeftBorder   = true;
    layoutDescription.onActionCallback = layoutTouchCallback;
    sharedContext.usage                = SHARE_CTX_CHOICE_WITH_DETAILS;
    choiceWithDetailsCtx.layoutCtx     = nbgl_layoutGet(&layoutDescription);
    choiceWithDetailsCtx.details       = details;

    nbgl_layoutAddHeader(choiceWithDetailsCtx.layoutCtx, &headerDesc);
    nbgl_layoutAddChoiceButtons(choiceWithDetailsCtx.layoutCtx, &buttonsInfo);
    centeredInfo.icon        = centerIcon;
    centeredInfo.title       = title;
    centeredInfo.description = message;
    centeredInfo.subText     = subMessage;
    nbgl_layoutAddContentCenter(choiceWithDetailsCtx.layoutCtx, &centeredInfo);

    if ((details != NULL) && (headerIcon != NULL)) {
        nbgl_layoutAddTopRightButton(
            choiceWithDetailsCtx.layoutCtx, headerIcon, CHOICE_DETAILS_TOKEN, TUNE_TAP_CASUAL);
    }

    nbgl_layoutDraw(choiceWithDetailsCtx.layoutCtx);
    nbgl_refreshSpecial(FULL_COLOR_PARTIAL_REFRESH);
}

/**
 * @brief Draws a page to confirm or not an action, described in a centered info (with info icon),
 * thanks to a button and a footer at the bottom of the page. The given callback is called if the
 * button is touched. If the footer is touched, the page is only "dismissed"
 * @note This page is displayed as a modal (so the content of the previous page will be visible when
 * dismissed).
 *
 * @param message string to set in center of page (32px)
 * @param subMessage string to set under message (24px) (can be NULL)
 * @param confirmText string to set in button, to confirm
 * @param cancelText string to set in footer, to reject
 * @param callback callback called when confirmation button is touched
 */
void nbgl_useCaseConfirm(const char     *message,
                         const char     *subMessage,
                         const char     *confirmText,
                         const char     *cancelText,
                         nbgl_callback_t callback)
{
    // Don't reset callback or nav context as this is just a modal.

    nbgl_pageConfirmationDescription_t info = {.cancelText           = cancelText,
                                               .centeredInfo.text1   = message,
                                               .centeredInfo.text2   = subMessage,
                                               .centeredInfo.text3   = NULL,
                                               .centeredInfo.style   = LARGE_CASE_INFO,
                                               .centeredInfo.icon    = &IMPORTANT_CIRCLE_ICON,
                                               .centeredInfo.offsetY = 0,
                                               .confirmationText     = confirmText,
                                               .confirmationToken    = CHOICE_TOKEN,
                                               .cancelToken          = CHOICE_TOKEN,
                                               .tuneId               = TUNE_TAP_CASUAL,
                                               .modal                = true};
    onModalConfirm                          = callback;
    if (modalPageContext != NULL) {
        nbgl_pageRelease(modalPageContext);
    }
    modalPageContext = nbgl_pageDrawConfirmation(&pageModalCallback, &info);
    nbgl_refreshSpecial(FULL_COLOR_PARTIAL_REFRESH);
}

/**
 * @brief Draws a page to represent an action, described in a centered info (with given icon),
 * thanks to a button at the bottom of the page. The given callback is called if the
 * button is touched.
 *
 * @param icon icon to set in centered info
 * @param message string to set in centered info
 * @param actionText string to set in button, for action
 * @param callback callback called when action button is touched
 */
void nbgl_useCaseAction(const nbgl_icon_details_t *icon,
                        const char                *message,
                        const char                *actionText,
                        nbgl_callback_t            callback)
{
    nbgl_pageContent_t content = {0};

    reset_callbacks_and_context();
    // memorize callback
    onAction = callback;

    content.tuneId                 = TUNE_TAP_CASUAL;
    content.type                   = INFO_BUTTON;
    content.infoButton.buttonText  = actionText;
    content.infoButton.text        = message;
    content.infoButton.icon        = icon;
    content.infoButton.buttonToken = ACTION_BUTTON_TOKEN;

    pageContext = nbgl_pageDrawGenericContent(&pageCallback, NULL, &content);
    nbgl_refreshSpecial(FULL_COLOR_PARTIAL_REFRESH);
}

/**
 * @brief Draws a review start page, with a centered message, a "tap to continue" container and a
 * "reject" footer
 *
 * @param icon icon to use in centered info
 * @param reviewTitle string to set in middle of page (in 32px font)
 * @param reviewSubTitle string to set under reviewTitle (in 24px font) (can be NULL)
 * @param rejectText string to set in footer, to reject review
 * @param continueCallback callback called when main panel is touched
 * @param rejectCallback callback called when footer is touched
 */
void nbgl_useCaseReviewStart(const nbgl_icon_details_t *icon,
                             const char                *reviewTitle,
                             const char                *reviewSubTitle,
                             const char                *rejectText,
                             nbgl_callback_t            continueCallback,
                             nbgl_callback_t            rejectCallback)
{
    nbgl_pageInfoDescription_t info = {.footerText       = rejectText,
                                       .footerToken      = QUIT_TOKEN,
                                       .tapActionText    = NULL,
                                       .isSwipeable      = true,
                                       .tapActionToken   = CONTINUE_TOKEN,
                                       .topRightStyle    = NO_BUTTON_STYLE,
                                       .actionButtonText = NULL,
                                       .tuneId           = TUNE_TAP_CASUAL};

    reset_callbacks_and_context();

    info.centeredInfo.icon    = icon;
    info.centeredInfo.text1   = reviewTitle;
    info.centeredInfo.text2   = reviewSubTitle;
    info.centeredInfo.text3   = "Swipe to review";
    info.centeredInfo.style   = LARGE_CASE_GRAY_INFO;
    info.centeredInfo.offsetY = 0;
    onQuit                    = rejectCallback;
    onContinue                = continueCallback;

#ifdef HAVE_PIEZO_SOUND
    // Play notification sound
    os_io_seph_cmd_piezo_play_tune(TUNE_LOOK_AT_ME);
#endif  // HAVE_PIEZO_SOUND

    pageContext = nbgl_pageDrawInfo(&pageCallback, NULL, &info);
    nbgl_refresh();
}

/**
 * @brief Draws a flow of pages of a review. A back key is available on top-left of the screen,
 * except in first page It is possible to go to next page thanks to "tap to continue".
 * @note  All tag/value pairs are provided in the API and the number of pages is automatically
 * computed, the last page being a long press one
 *
 * @param tagValueList list of tag/value pairs
 * @param infoLongPress information to build the last page
 * @param rejectText text to use in footer
 * @param callback callback called when transaction is accepted (param is true) or rejected (param
 * is false)
 */
void nbgl_useCaseStaticReview(const nbgl_contentTagValueList_t *tagValueList,
                              const nbgl_pageInfoLongPress_t   *infoLongPress,
                              const char                       *rejectText,
                              nbgl_choiceCallback_t             callback)
{
    uint8_t offset = 0;

    if (!isTagValueListValid(tagValueList)) {
        if (callback != NULL) {
            callback(false);
        }
        return;
    }
    reset_callbacks_and_context();

    // memorize context
    onChoice                              = callback;
    navType                               = GENERIC_NAV;
    pageTitle                             = NULL;
    bundleNavContext.review.operationType = TYPE_OPERATION;

    genericContext.genericContents.contentsList = localContentsList;
    memset(localContentsList, 0, 2 * sizeof(nbgl_content_t));

    if (tagValueList != NULL && tagValueList->nbPairs != 0) {
        localContentsList[offset].type = TAG_VALUE_LIST;
        memcpy(&localContentsList[offset].content.tagValueList,
               tagValueList,
               sizeof(nbgl_contentTagValueList_t));
        offset++;
    }

    localContentsList[offset].type = INFO_LONG_PRESS;
    memcpy(&localContentsList[offset].content.infoLongPress,
           infoLongPress,
           sizeof(nbgl_pageInfoLongPress_t));
    localContentsList[offset].content.infoLongPress.longPressToken = CONFIRM_TOKEN;
    offset++;

    genericContext.genericContents.nbContents = offset;

    // compute number of pages & fill navigation structure
    uint8_t nbPages = getNbPagesForGenericContents(&genericContext.genericContents, 0, false);
    UNUSED(rejectText);
    prepareNavInfo(true, nbPages, getRejectReviewText(TYPE_OPERATION));

    displayGenericContextPage(0, true);
}

/**
 * @brief Similar to @ref nbgl_useCaseStaticReview() but with a simple button/footer pair instead of
 * a long press button/footer pair.
 * @note  All tag/value pairs are provided in the API and the number of pages is automatically
 * computed, the last page being a long press one
 *
 * @param tagValueList list of tag/value pairs
 * @param infoLongPress information to build the last page (even if not a real long press, the info
 * is the same)
 * @param rejectText text to use in footer
 * @param callback callback called when transaction is accepted (param is true) or rejected (param
 * is false)
 */
void nbgl_useCaseStaticReviewLight(const nbgl_contentTagValueList_t *tagValueList,
                                   const nbgl_pageInfoLongPress_t   *infoLongPress,
                                   const char                       *rejectText,
                                   nbgl_choiceCallback_t             callback)
{
    uint8_t offset = 0;

    if (!isTagValueListValid(tagValueList)) {
        if (callback != NULL) {
            callback(false);
        }
        return;
    }
    reset_callbacks_and_context();

    // memorize context
    onChoice  = callback;
    navType   = GENERIC_NAV;
    pageTitle = NULL;

    genericContext.genericContents.contentsList = localContentsList;
    memset(localContentsList, 0, 2 * sizeof(nbgl_content_t));

    if (tagValueList != NULL && tagValueList->nbPairs != 0) {
        localContentsList[offset].type = TAG_VALUE_LIST;
        memcpy(&localContentsList[offset].content.tagValueList,
               tagValueList,
               sizeof(nbgl_contentTagValueList_t));
        offset++;
    }

    localContentsList[offset].type                           = INFO_BUTTON;
    localContentsList[offset].content.infoButton.text        = infoLongPress->text;
    localContentsList[offset].content.infoButton.icon        = infoLongPress->icon;
    localContentsList[offset].content.infoButton.buttonText  = infoLongPress->longPressText;
    localContentsList[offset].content.infoButton.buttonToken = CONFIRM_TOKEN;
    localContentsList[offset].content.infoButton.tuneId      = TUNE_TAP_CASUAL;
    offset++;

    genericContext.genericContents.nbContents = offset;

    // compute number of pages & fill navigation structure
    uint8_t nbPages = getNbPagesForGenericContents(&genericContext.genericContents, 0, false);
    UNUSED(rejectText);
    prepareNavInfo(true, nbPages, getRejectReviewText(TYPE_OPERATION));

    displayGenericContextPage(0, true);
}

/**
 * @brief Draws a flow of pages of a review. Navigation operates with either swipe or navigation
 * keys at bottom right. The last page contains a long-press button with the given finishTitle and
 * the given icon.
 * @note  All tag/value pairs are provided in the API and the number of pages is automatically
 * computed, the last page being a long press one
 *
 * @param operationType type of operation (Operation, Transaction, Message)
 * @param tagValueList list of tag/value pairs
 * @param icon icon used on first and last review page
 * @param reviewTitle string used in the first review page
 * @param reviewSubTitle string to set under reviewTitle (can be NULL)
 * @param finishTitle string used in the last review page
 * @param choiceCallback callback called when operation is accepted (param is true) or rejected
 * (param is false)
 */
void nbgl_useCaseReview(nbgl_operationType_t              operationType,
                        const nbgl_contentTagValueList_t *tagValueList,
                        const nbgl_icon_details_t        *icon,
                        const char                       *reviewTitle,
                        const char                       *reviewSubTitle,
                        const char                       *finishTitle,
                        nbgl_choiceCallback_t             choiceCallback)
{
    reset_callbacks_and_context();

    useCaseReview(operationType,
                  tagValueList,
                  icon,
                  reviewTitle,
                  reviewSubTitle,
                  finishTitle,
                  NULL,
                  choiceCallback,
                  false,
                  true);
}

/**
 * @brief Draws a flow of pages of a blind-signing review. The review is preceded by a warning page
 *
 * Navigation operates with either swipe or navigation
 * keys at bottom right. The last page contains a long-press button with the given finishTitle and
 * the given icon.
 * @note  All tag/value pairs are provided in the API and the number of pages is automatically
 * computed, the last page being a long press one
 *
 * @param operationType type of operation (Operation, Transaction, Message)
 * @param tagValueList list of tag/value pairs
 * @param icon icon used on first and last review page
 * @param reviewTitle string used in the first review page
 * @param reviewSubTitle string to set under reviewTitle (can be NULL)
 * @param finishTitle string used in the last review page
 * @param tipBox parameter to build a tip-box and necessary modal (can be NULL)
 * @param choiceCallback callback called when operation is accepted (param is true) or rejected
 * (param is false)
 */
void nbgl_useCaseReviewBlindSigning(nbgl_operationType_t              operationType,
                                    const nbgl_contentTagValueList_t *tagValueList,
                                    const nbgl_icon_details_t        *icon,
                                    const char                       *reviewTitle,
                                    const char                       *reviewSubTitle,
                                    const char                       *finishTitle,
                                    const nbgl_tipBox_t              *tipBox,
                                    nbgl_choiceCallback_t             choiceCallback)
{
    nbgl_useCaseAdvancedReview(operationType,
                               tagValueList,
                               icon,
                               reviewTitle,
                               reviewSubTitle,
                               finishTitle,
                               tipBox,
                               &blindSigningWarning,
                               choiceCallback);
}

/**
 * @brief Draws a flow of pages of a review requiring if necessary a warning page before the review.
 * Moreover, the first and last pages of review display a top-right button, that displays more
 * information about the warnings
 *
 * Navigation operates with either swipe or navigation
 * keys at bottom right. The last page contains a long-press button with the given finishTitle and
 * the given icon.
 * @note  All tag/value pairs are provided in the API and the number of pages is automatically
 * computed, the last page being a long press one
 *
 * @param operationType type of operation (Operation, Transaction, Message)
 * @param tagValueList list of tag/value pairs
 * @param icon icon used on first and last review page
 * @param reviewTitle string used in the first review page
 * @param reviewSubTitle string to set under reviewTitle (can be NULL)
 * @param finishTitle string used in the last review page
 * @param tipBox parameter to build a tip-box and necessary modal (can be NULL)
 * @param warning structure to build the initial warning page (can be NULL)
 * @param choiceCallback callback called when operation is accepted (param is true) or rejected
 * (param is false)
 */
void nbgl_useCaseAdvancedReview(nbgl_operationType_t              operationType,
                                const nbgl_contentTagValueList_t *tagValueList,
                                const nbgl_icon_details_t        *icon,
                                const char                       *reviewTitle,
                                const char                       *reviewSubTitle,
                                const char                       *finishTitle,
                                const nbgl_tipBox_t              *tipBox,
                                const nbgl_warning_t             *warning,
                                nbgl_choiceCallback_t             choiceCallback)
{
    reset_callbacks_and_context();

    // memorize tipBox because it can be in the call stack of the caller
    if (tipBox != NULL) {
        memcpy(&activeTipBox, tipBox, sizeof(activeTipBox));
    }
    // if no warning at all, it's a simple review
    if (isWarningEmpty(warning)) {
        useCaseReview(operationType,
                      tagValueList,
                      icon,
                      reviewTitle,
                      reviewSubTitle,
                      finishTitle,
                      tipBox,
                      choiceCallback,
                      false,
                      true);
        return;
    }
    if (warning->predefinedSet == (1 << W3C_NO_THREAT_WARN)) {
        operationType |= NO_THREAT_OPERATION;
    }
    else if (warning->predefinedSet != 0) {
        operationType |= RISKY_OPERATION;
    }
    sharedContext.usage              = SHARE_CTX_REVIEW_WITH_WARNING;
    reviewWithWarnCtx.isStreaming    = false;
    reviewWithWarnCtx.operationType  = operationType;
    reviewWithWarnCtx.tagValueList   = tagValueList;
    reviewWithWarnCtx.icon           = icon;
    reviewWithWarnCtx.reviewTitle    = reviewTitle;
    reviewWithWarnCtx.reviewSubTitle = reviewSubTitle;
    reviewWithWarnCtx.finishTitle    = finishTitle;
    reviewWithWarnCtx.warning        = normalizeWarning(warning);
    reviewWithWarnCtx.choiceCallback = choiceCallback;

    // if the warning contains a prelude, display it first
    if (reviewWithWarnCtx.warning->prelude) {
        displayPrelude();
    }
    // display the initial warning only of a risk/threat or blind signing or prelude
    else if (HAS_INITIAL_WARNING(reviewWithWarnCtx.warning)) {
        displayInitialWarning();
    }
    else {
        useCaseReview(operationType,
                      tagValueList,
                      icon,
                      reviewTitle,
                      reviewSubTitle,
                      finishTitle,
                      tipBox,
                      choiceCallback,
                      false,
                      true);
    }
}

/**
 * @brief Draws a flow of pages of a light review. Navigation operates with either swipe or
 * navigation keys at bottom right. The last page contains a button/footer with the given
 * finishTitle and the given icon.
 * @note  All tag/value pairs are provided in the API and the number of pages is automatically
 * computed, the last page being a short press one
 *
 * @param operationType type of operation (Operation, Transaction, Message)
 * @param tagValueList list of tag/value pairs
 * @param icon icon used on first and last review page
 * @param reviewTitle string used in the first review page
 * @param reviewSubTitle string to set under reviewTitle (can be NULL)
 * @param finishTitle string used in the last review page
 * @param choiceCallback callback called when operation is accepted (param is true) or rejected
 * (param is false)
 */
void nbgl_useCaseReviewLight(nbgl_operationType_t              operationType,
                             const nbgl_contentTagValueList_t *tagValueList,
                             const nbgl_icon_details_t        *icon,
                             const char                       *reviewTitle,
                             const char                       *reviewSubTitle,
                             const char                       *finishTitle,
                             nbgl_choiceCallback_t             choiceCallback)
{
    reset_callbacks_and_context();

    useCaseReview(operationType,
                  tagValueList,
                  icon,
                  reviewTitle,
                  reviewSubTitle,
                  finishTitle,
                  NULL,
                  choiceCallback,
                  true,
                  true);
}

/**
 * @brief Draws a flow of pages of a review with automatic pagination depending on content
 *        to be displayed that is passed through contents.
 *
 * @param contents contents to be displayed
 * @param rejectText text to use in footer
 * @param rejectCallback callback called when reject is pressed
 */
void nbgl_useCaseGenericReview(const nbgl_genericContents_t *contents,
                               const char                   *rejectText,
                               nbgl_callback_t               rejectCallback)
{
    nbgl_useCaseGenericReviewWithTitle(contents, NULL, rejectText, rejectCallback);
}

/**
 * @brief Same as @ref nbgl_useCaseGenericReview(), with a title in the header of every page.
 *
 * @param contents contents to be displayed
 * @param title text of the header (no back arrow), or NULL for no header
 * @param rejectText text to use in footer
 * @param rejectCallback callback called when reject is pressed
 */
void nbgl_useCaseGenericReviewWithTitle(const nbgl_genericContents_t *contents,
                                        const char                   *title,
                                        const char                   *rejectText,
                                        nbgl_callback_t               rejectCallback)
{
    if (!isGenericContentsValid(contents)) {
        if (rejectCallback != NULL) {
            rejectCallback();
        }
        return;
    }
    reset_callbacks_and_context();

    // memorize context
    onQuit                                = rejectCallback;
    navType                               = GENERIC_NAV;
    pageTitle                             = title;
    bundleNavContext.review.operationType = TYPE_OPERATION;

    memcpy(&genericContext.genericContents, contents, sizeof(nbgl_genericContents_t));

    // compute number of pages & fill navigation structure
    uint8_t nbPages = getNbPagesForGenericContents(&genericContext.genericContents, 0, false);
    prepareNavInfo(true, nbPages, rejectText);
    navInfo.quitToken = QUIT_TOKEN;

#ifdef HAVE_PIEZO_SOUND
    // Play notification sound
    os_io_seph_cmd_piezo_play_tune(TUNE_LOOK_AT_ME);
#endif  // HAVE_PIEZO_SOUND

    displayGenericContextPage(0, true);
}

/**
 * @brief Start drawing the flow of pages of a review.
 * @note  This should be followed by calls to nbgl_useCaseReviewStreamingContinue and finally to
 *        nbgl_useCaseReviewStreamingFinish.
 *
 * @param operationType type of operation (Operation, Transaction, Message)
 * @param icon icon used on first and last review page
 * @param reviewTitle string used in the first review page
 * @param reviewSubTitle string to set under reviewTitle (can be NULL)
 * @param choiceCallback callback called when more operation data are needed (param is true) or
 * operation is rejected (param is false)
 */
void nbgl_useCaseReviewStreamingStart(nbgl_operationType_t       operationType,
                                      const nbgl_icon_details_t *icon,
                                      const char                *reviewTitle,
                                      const char                *reviewSubTitle,
                                      nbgl_choiceCallback_t      choiceCallback)
{
    reset_callbacks_and_context();

    useCaseReviewStreamingStart(
        operationType, icon, reviewTitle, reviewSubTitle, choiceCallback, true);
}

/**
 * @brief Start drawing the flow of pages of a blind-signing review. The review is preceded by a
 * warning page
 * @note  This should be followed by calls to nbgl_useCaseReviewStreamingContinue and finally to
 *        nbgl_useCaseReviewStreamingFinish.
 *
 * @param operationType type of operation (Operation, Transaction, Message)
 * @param icon icon used on first and last review page
 * @param reviewTitle string used in the first review page
 * @param reviewSubTitle string to set under reviewTitle (can be NULL)
 * @param choiceCallback callback called when more operation data are needed (param is true) or
 * operation is rejected (param is false)
 */
void nbgl_useCaseReviewStreamingBlindSigningStart(nbgl_operationType_t       operationType,
                                                  const nbgl_icon_details_t *icon,
                                                  const char                *reviewTitle,
                                                  const char                *reviewSubTitle,
                                                  nbgl_choiceCallback_t      choiceCallback)
{
    nbgl_useCaseAdvancedReviewStreamingStart(
        operationType, icon, reviewTitle, reviewSubTitle, &blindSigningWarning, choiceCallback);
}

/**
 * @brief Start drawing the flow of pages of a blind-signing review. The review is preceded by a
 * warning page if needed
 * @note  This should be followed by calls to @ref nbgl_useCaseReviewStreamingContinue and finally
 * to
 *        @ref nbgl_useCaseReviewStreamingFinish.
 *
 * @param operationType type of operation (Operation, Transaction, Message)
 * @param icon icon used on first and last review page
 * @param reviewTitle string used in the first review page
 * @param reviewSubTitle string to set under reviewTitle (can be NULL)
 * @param warning structure to build the initial warning page (cannot be NULL)
 * @param choiceCallback callback called when more operation data are needed (param is true) or
 * operation is rejected (param is false)
 */
void nbgl_useCaseAdvancedReviewStreamingStart(nbgl_operationType_t       operationType,
                                              const nbgl_icon_details_t *icon,
                                              const char                *reviewTitle,
                                              const char                *reviewSubTitle,
                                              const nbgl_warning_t      *warning,
                                              nbgl_choiceCallback_t      choiceCallback)
{
    reset_callbacks_and_context();

    // if no warning at all, it's a simple review
    if (isWarningEmpty(warning)) {
        useCaseReviewStreamingStart(
            operationType, icon, reviewTitle, reviewSubTitle, choiceCallback, true);
        return;
    }
    if (warning->predefinedSet == (1 << W3C_NO_THREAT_WARN)) {
        operationType |= NO_THREAT_OPERATION;
    }
    else if (warning->predefinedSet != 0) {
        operationType |= RISKY_OPERATION;
    }

    sharedContext.usage              = SHARE_CTX_REVIEW_WITH_WARNING;
    reviewWithWarnCtx.isStreaming    = true;
    reviewWithWarnCtx.operationType  = operationType;
    reviewWithWarnCtx.icon           = icon;
    reviewWithWarnCtx.reviewTitle    = reviewTitle;
    reviewWithWarnCtx.reviewSubTitle = reviewSubTitle;
    reviewWithWarnCtx.choiceCallback = choiceCallback;
    reviewWithWarnCtx.warning        = normalizeWarning(warning);

    // if the warning contains a prelude, display it first
    if (reviewWithWarnCtx.warning->prelude) {
        displayPrelude();
    }
    // display the initial warning only of a risk/threat or blind signing
    else if (HAS_INITIAL_WARNING(reviewWithWarnCtx.warning)) {
        displayInitialWarning();
    }
    else {
        useCaseReviewStreamingStart(
            operationType, icon, reviewTitle, reviewSubTitle, choiceCallback, true);
    }
}

/**
 * @brief Continue drawing the flow of pages of a review.
 * @note  This should be called after a call to nbgl_useCaseReviewStreamingStart and can be followed
 *        by others calls to nbgl_useCaseReviewStreamingContinue and finally to
 *        nbgl_useCaseReviewStreamingFinish.
 *
 * @param tagValueList list of tag/value pairs
 * @param choiceCallback callback called when more operation data are needed (param is true) or
 * operation is rejected (param is false)
 * @param skipCallback callback called when skip button is pressed (if operationType has the @ref
 * SKIPPABLE_OPERATION in @ref nbgl_useCaseReviewStreamingStart)
 * @ref nbgl_useCaseReviewStreamingFinish shall then be called.
 */
void nbgl_useCaseReviewStreamingContinueExt(const nbgl_contentTagValueList_t *tagValueList,
                                            nbgl_choiceCallback_t             choiceCallback,
                                            nbgl_callback_t                   skipCallback)
{
    if ((tagValueList == NULL) || !isTagValueListValid(tagValueList)) {
        if (choiceCallback != NULL) {
            choiceCallback(false);
        }
        return;
    }
    // Should follow a call to nbgl_useCaseReviewStreamingStart
    // Keep the shared context set up by the streaming start.
    memset(&genericContext, 0, offsetof(GenericContext_t, sharedCtx));

    bundleNavContext.reviewStreaming.choiceCallback = choiceCallback;
    bundleNavContext.reviewStreaming.skipCallback   = skipCallback;

    // memorize context
    onChoice  = bundleNavReviewStreamingChoice;
    navType   = STREAMING_NAV;
    pageTitle = NULL;

    genericContext.genericContents.contentsList = localContentsList;
    genericContext.genericContents.nbContents   = 1;
    memset(localContentsList, 0, 1 * sizeof(nbgl_content_t));

    // Then the tag/value pairs
    STARTING_CONTENT.type = TAG_VALUE_LIST;
    memcpy(
        &STARTING_CONTENT.content.tagValueList, tagValueList, sizeof(nbgl_contentTagValueList_t));

    // compute number of pages & fill navigation structure
    bundleNavContext.reviewStreaming.stepPageNb = getNbPagesForGenericContents(
        &genericContext.genericContents,
        0,
        (bundleNavContext.reviewStreaming.operationType & SKIPPABLE_OPERATION));
    prepareNavInfo(true,
                   NBGL_NO_PROGRESS_INDICATOR,
                   getRejectReviewText(bundleNavContext.reviewStreaming.operationType));
    // if the operation is skippable
    if (bundleNavContext.reviewStreaming.operationType & SKIPPABLE_OPERATION) {
        navInfo.progressIndicator = false;
        navInfo.skipText          = "Skip";
        navInfo.skipToken         = SKIP_TOKEN;
    }

    displayGenericContextPage(0, true);
}

/**
 * @brief Continue drawing the flow of pages of a review.
 * @note  This should be called after a call to nbgl_useCaseReviewStreamingStart and can be followed
 *        by others calls to nbgl_useCaseReviewStreamingContinue and finally to
 *        nbgl_useCaseReviewStreamingFinish.
 *
 * @param tagValueList list of tag/value pairs
 * @param choiceCallback callback called when more operation data are needed (param is true) or
 * operation is rejected (param is false)
 */
void nbgl_useCaseReviewStreamingContinue(const nbgl_contentTagValueList_t *tagValueList,
                                         nbgl_choiceCallback_t             choiceCallback)
{
    nbgl_useCaseReviewStreamingContinueExt(tagValueList, choiceCallback, NULL);
}

/**
 * @brief finish drawing the flow of pages of a review.
 * @note  This should be called after a call to nbgl_useCaseReviewStreamingContinue.
 *
 * @param finishTitle string used in the last review page
 * @param choiceCallback callback called when more operation is approved (param is true) or is
 * rejected (param is false)
 */
void nbgl_useCaseReviewStreamingFinish(const char           *finishTitle,
                                       nbgl_choiceCallback_t choiceCallback)
{
    // Should follow a call to nbgl_useCaseReviewStreamingContinue
    // Keep the shared context set up by the streaming start.
    memset(&genericContext, 0, offsetof(GenericContext_t, sharedCtx));

    bundleNavContext.reviewStreaming.choiceCallback = choiceCallback;

    // memorize context
    onChoice  = bundleNavReviewStreamingChoice;
    navType   = STREAMING_NAV;
    pageTitle = NULL;

    genericContext.genericContents.contentsList = localContentsList;
    genericContext.genericContents.nbContents   = 1;
    memset(localContentsList, 0, 1 * sizeof(nbgl_content_t));

    // Eventually the long press page
    STARTING_CONTENT.type = INFO_LONG_PRESS;
    prepareReviewLastPage(bundleNavContext.reviewStreaming.operationType,
                          &STARTING_CONTENT.content.infoLongPress,
                          bundleNavContext.reviewStreaming.icon,
                          finishTitle);

    // compute number of pages & fill navigation structure
    bundleNavContext.reviewStreaming.stepPageNb = getNbPagesForGenericContents(
        &genericContext.genericContents,
        0,
        (bundleNavContext.reviewStreaming.operationType & SKIPPABLE_OPERATION));
    prepareNavInfo(true, 1, getRejectReviewText(bundleNavContext.reviewStreaming.operationType));

    displayGenericContextPage(0, true);
}

/**
 * @deprecated
 * See #nbgl_useCaseAddressReview
 */
void nbgl_useCaseAddressConfirmationExt(const char                       *address,
                                        nbgl_choiceCallback_t             callback,
                                        const nbgl_contentTagValueList_t *tagValueList)
{
    if (!isAddressReviewable(address) || !isTagValueListValid(tagValueList)) {
        if (callback != NULL) {
            callback(false);
        }
        return;
    }
    reset_callbacks_and_context();
    memset(&addressConfirmationContext, 0, sizeof(addressConfirmationContext));

    // save context
    onChoice  = callback;
    navType   = GENERIC_NAV;
    pageTitle = NULL;

    genericContext.genericContents.contentsList = localContentsList;
    genericContext.genericContents.nbContents   = (tagValueList == NULL) ? 1 : 2;
    memset(localContentsList, 0, 2 * sizeof(nbgl_content_t));
    prepareAddressConfirmationPages(
        address, tagValueList, &STARTING_CONTENT, &localContentsList[1]);

    // fill navigation structure, common to all pages
    uint8_t nbPages = getNbPagesForGenericContents(&genericContext.genericContents, 0, false);

    prepareNavInfo(true, nbPages, "Cancel");

#ifdef HAVE_PIEZO_SOUND
    // Play notification sound
    os_io_seph_cmd_piezo_play_tune(TUNE_LOOK_AT_ME);
#endif  // HAVE_PIEZO_SOUND

    displayGenericContextPage(0, true);
}

/**
 * @brief Draws a flow of pages of an extended address verification page.
 * A back key is available on top-left of the screen,
 * except in first page It is possible to go to next page thanks to "tap to continue".
 * @note  All tag/value pairs are provided in the API and the number of pages is automatically
 * computed, the last page being a long press one
 *
 * @param address address to confirm (NULL terminated string)
 * @param additionalTagValueList list of tag/value pairs (can be NULL) (must be persistent because
 * no copy)
 * @param icon icon used on the first review page
 * @param reviewTitle string used in the first review page
 * @param reviewSubTitle string to set under reviewTitle (can be NULL)
 * @param choiceCallback callback called when transaction is accepted (param is true) or rejected
 * (param is false)
 */
void nbgl_useCaseAddressReview(const char                       *address,
                               const nbgl_contentTagValueList_t *additionalTagValueList,
                               const nbgl_icon_details_t        *icon,
                               const char                       *reviewTitle,
                               const char                       *reviewSubTitle,
                               nbgl_choiceCallback_t             choiceCallback)
{
    if (!isAddressReviewable(address) || !isTagValueListValid(additionalTagValueList)) {
        if (choiceCallback != NULL) {
            choiceCallback(false);
        }
        return;
    }
    reset_callbacks_and_context();

    // release a potential modal
    if (addressConfirmationContext.modalLayout) {
        nbgl_layoutRelease(addressConfirmationContext.modalLayout);
    }
    memset(&addressConfirmationContext, 0, sizeof(addressConfirmationContext));

    // save context
    onChoice                              = choiceCallback;
    navType                               = GENERIC_NAV;
    pageTitle                             = NULL;
    bundleNavContext.review.operationType = TYPE_OPERATION;

    genericContext.genericContents.contentsList = localContentsList;
    memset(localContentsList, 0, 3 * sizeof(nbgl_content_t));

    // First a centered info
    STARTING_CONTENT.type = EXTENDED_CENTER;
    prepareReviewFirstPage(
        &STARTING_CONTENT.content.extendedCenter.contentCenter, icon, reviewTitle, reviewSubTitle);
    STARTING_CONTENT.content.extendedCenter.contentCenter.subText = "Swipe to continue";

    // Then the address confirmation pages
    prepareAddressConfirmationPages(
        address, additionalTagValueList, &localContentsList[1], &localContentsList[2]);

    // fill navigation structure, common to all pages
    genericContext.genericContents.nbContents
        = (localContentsList[2].type == TAG_VALUE_CONFIRM) ? 3 : 2;
    uint8_t nbPages = getNbPagesForGenericContents(&genericContext.genericContents, 0, false);

    prepareNavInfo(true, nbPages, "Cancel");

#ifdef HAVE_PIEZO_SOUND
    // Play notification sound
    os_io_seph_cmd_piezo_play_tune(TUNE_LOOK_AT_ME);
#endif  // HAVE_PIEZO_SOUND

    displayGenericContextPage(0, true);
}

/**
 * @brief draw a spinner page with the given parameters. The spinner will "turn" automatically every
 * 800 ms
 * @note If called several time in a raw, it can be used to "turn" the corner, for example when
 * used in a long mono-process, preventing the automatic update.
 *
 * @param text text to use under spinner
 */
void nbgl_useCaseSpinner(const char *text)
{
    // if the previous Use Case was not Spinner, fresh start
    if (genericContext.type != USE_CASE_SPINNER) {
        memset(&genericContext, 0, sizeof(genericContext));
        genericContext.type                        = USE_CASE_SPINNER;
        nbgl_layoutDescription_t layoutDescription = {0};

        layoutDescription.withLeftBorder = true;

        genericContext.backgroundLayout = nbgl_layoutGet(&layoutDescription);

        nbgl_layoutAddSpinner(
            genericContext.backgroundLayout, text, NULL, genericContext.spinnerPosition);

        nbgl_layoutDraw(genericContext.backgroundLayout);
        nbgl_refreshSpecial(FULL_COLOR_PARTIAL_REFRESH);
    }
    else {
        // otherwise increment spinner
        genericContext.spinnerPosition++;
        // there are only NB_SPINNER_POSITIONSpositions
        if (genericContext.spinnerPosition == NB_SPINNER_POSITIONS) {
            genericContext.spinnerPosition = 0;
        }
        int ret = nbgl_layoutUpdateSpinner(
            genericContext.backgroundLayout, text, NULL, genericContext.spinnerPosition);
        if (ret == 1) {
            nbgl_refreshSpecial(BLACK_AND_WHITE_FAST_REFRESH);
        }
        else if (ret == 2) {
            nbgl_refreshSpecial(FULL_COLOR_PARTIAL_REFRESH);
        }
    }
}

#ifdef NBGL_KEYPAD
/**
 * @brief draws a standard keypad modal page. It contains
 *        - a navigation bar at the top
 *        - a title for the pin code
 *        - a digit entry (visible or hidden)
 *        - the keypad at the bottom
 *
 * @note callbacks allow to control the behavior.
 *       backspace and validation button are shown/hidden automatically
 *
 * @param title string to set in pin code title
 * @param minDigits pin minimum number of digits
 * @param maxDigits maximum number of digits to be displayed (at most @ref KEYPAD_MAX_DIGITS)
 * @param shuffled if set to true, digits are shuffled in keypad
 * @param hidden if set to true, digits are hidden in keypad
 * @param validatePinCallback function calledto validate the pin code
 * @param backCallback callback called title is pressed
 */
void nbgl_useCaseKeypad(const char             *title,
                        uint8_t                 minDigits,
                        uint8_t                 maxDigits,
                        bool                    shuffled,
                        bool                    hidden,
                        nbgl_pinValidCallback_t validatePinCallback,
                        nbgl_callback_t         backCallback)
{
    nbgl_layoutDescription_t layoutDescription = {0};
    nbgl_layoutHeader_t      headerDesc        = {.type               = HEADER_BACK_AND_TEXT,
                                                  .separationLine     = true,
                                                  .backAndText.token  = BACK_TOKEN,
                                                  .backAndText.tuneId = TUNE_TAP_CASUAL};
    int                      status            = -1;

    if ((minDigits > KEYPAD_MAX_DIGITS) || (maxDigits > KEYPAD_MAX_DIGITS)) {
        LOG_WARN(USE_CASE_LOGGER,
                 "nbgl_useCaseKeypad(): digits out of range (%d/%d > %d)\n",
                 minDigits,
                 maxDigits,
                 KEYPAD_MAX_DIGITS);
        return;
    }

    reset_callbacks_and_context();
    // reset the keypad context
    memset(&keypadContext, 0, sizeof(KeypadContext_t));

    // memorize context
    onQuit = backCallback;

    // get a layout
    layoutDescription.onActionCallback = keypadGeneric_cb;
    keypadContext.layoutCtx            = nbgl_layoutGet(&layoutDescription);
    keypadContext.hidden               = hidden;

    // set back key in header
    nbgl_layoutAddHeader(keypadContext.layoutCtx, &headerDesc);

    // add keypad
    status = nbgl_layoutAddKeypad(keypadContext.layoutCtx, keypadCallback, shuffled);
    if (status < 0) {
        LOG_WARN(
            USE_CASE_LOGGER, "nbgl_useCaseKeypad(): layout setup failed (status=%d)\n", status);
        return;
    }
    // add keypad content
    status = nbgl_layoutAddKeypadContent(
        keypadContext.layoutCtx, title, keypadContext.hidden, maxDigits, "");
    if (status < 0) {
        LOG_WARN(
            USE_CASE_LOGGER, "nbgl_useCaseKeypad(): layout setup failed (status=%d)\n", status);
        return;
    }

    // validation pin callback
    keypadContext.onValidatePin = validatePinCallback;
    // pin code acceptable lengths
    keypadContext.pinMinDigits = minDigits;
    keypadContext.pinMaxDigits = maxDigits;

    nbgl_layoutDraw(keypadContext.layoutCtx);
    nbgl_refreshSpecialWithPostRefresh(FULL_COLOR_CLEAN_REFRESH, POST_REFRESH_FORCE_POWER_ON);
}
#endif  // NBGL_KEYPAD

#ifdef NBGL_KEYBOARD
/**
 * @brief Draws a standard keyboard modal page for text input. It contains:
 *        - a navigation bar at the top (with back button)
 *        - a centered title
 *        - an entry area for the text being entered
 *        - the keyboard at the bottom
 *        - either a confirmation button or suggestion buttons above the keyboard (depending on
 * type)
 *
 * @note The keyboard supports different modes (lowercase, uppercase, digits, special characters)
 *       and can be configured to show only letters or all characters.
 *
 * @param params pointer to a structure containing:
 *          - type: KEYBOARD_WITH_BUTTON or KEYBOARD_WITH_SUGGESTIONS
 *          - title: string to display as page title
 *          - entryBuffer: buffer to store the entered text
 *          - entryMaxLen: maximum length of text that can be entered (entryBuffer must be at
 *            least entryMaxLen + 1 bytes long, for the NUL terminator)
 *          - mode: initial keyboard mode (MODE_LOWER, MODE_UPPER, MODE_DIGITS, MODE_SPECIAL)
 *          - lettersOnly: if true, only letter keys and Backspace are shown
 *          - numbered: (Touch only) if true, text is preceded by 'number.'
 *          - number: (Touch only) number used to build 'number.' prefix
 *          - casing: (Touch only) keyboard casing mode
 *          - obfuscated: (Touch only) if true, entered text and suggestions use the obfuscated font
 *          - confirmationParams: (if type is KEYBOARD_WITH_BUTTON) button configuration
 *          - suggestionParams: (if type is KEYBOARD_WITH_SUGGESTIONS) suggestions configuration
 * @param backCallback callback called when the back button is pressed
 */
void nbgl_useCaseKeyboard(const nbgl_keyboardParams_t *params, nbgl_callback_t backCallback)
{
    // clang-format off
    nbgl_layoutDescription_t layoutDescription = {.onActionCallback = keyboardGeneric_cb};
    nbgl_layoutHeader_t      headerDesc        = {.type               = HEADER_BACK_AND_TEXT,
                                                  .backAndText.token  = BACK_TOKEN,
                                                  .backAndText.tuneId = TUNE_TAP_CASUAL};
    nbgl_layoutKbd_t         kbdInfo           = {.callback = &keyboardCallback,
                                                  .lettersOnly = params->lettersOnly,
                                                  .mode = params->mode,
                                                  .casing = params->casing};
    int status = -1;
    // clang-format on

    // the buffer must at least hold one character and its NUL terminator
    if ((params->entryBuffer == NULL) || (params->entryMaxLen == 0)) {
        LOG_WARN(USE_CASE_LOGGER, "nbgl_useCaseKeyboard(): invalid entry buffer\n");
        return;
    }

    reset_callbacks_and_context();
    // reset the keyboard context
    memset(&keyboardContext, 0, sizeof(KeyboardContext_t));

    // memorize context
    onQuit = backCallback;

    // get a layout
    keyboardContext.layoutCtx = nbgl_layoutGet(&layoutDescription);

    // set back key in header
    nbgl_layoutAddHeader(keyboardContext.layoutCtx, &headerDesc);

    // Add keyboard
    status = nbgl_layoutAddKeyboard(keyboardContext.layoutCtx, &kbdInfo);
    if (status < 0) {
        LOG_WARN(
            USE_CASE_LOGGER, "nbgl_useCaseKeyboard(): layout setup failed (status=%d)\n", status);
        return;
    }
    keyboardContext.keyboardIndex  = status;
    keyboardContext.casing         = params->casing;
    keyboardContext.entryBuffer    = PIC(params->entryBuffer);
    keyboardContext.entryMaxLen    = params->entryMaxLen;
    keyboardContext.entryBuffer[0] = '\0';
    // add keyboard content
    keyboardContext.keyboardContent = (nbgl_layoutKeyboardContent_t){
        .type       = params->type,
        .title      = PIC(params->title),
        .numbered   = params->numbered,
        .number     = params->number,
        .obfuscated = params->obfuscated,
        .text       = keyboardContext.entryBuffer,
        .textToken  = KEYBOARD_CROSS_TOKEN,
        .tuneId     = TUNE_TAP_CASUAL,
    };
    switch (params->type) {
        case KEYBOARD_WITH_BUTTON:
            onAction = PIC(params->confirmationParams.onButtonCallback);
            keyboardContext.keyboardContent.confirmationButton = (nbgl_layoutConfirmationButton_t){
                .text   = PIC(params->confirmationParams.buttonText),
                .token  = KEYBOARD_BUTTON_TOKEN,
                .active = true,
            };
            break;
        case KEYBOARD_WITH_SUGGESTIONS:
            onControls = PIC(params->suggestionParams.onButtonCallback);
            keyboardContext.getSuggestionButtons
                = PIC(params->suggestionParams.updateButtonsCallback);
            keyboardContext.keyboardContent.suggestionButtons = (nbgl_layoutSuggestionButtons_t){
                .buttons          = PIC(params->suggestionParams.buttons),
                .firstButtonToken = params->suggestionParams.firstButtonToken,
            };
            break;
        default:
            return;
    }
    status = nbgl_layoutAddKeyboardContent(keyboardContext.layoutCtx,
                                           &keyboardContext.keyboardContent);
    if (status < 0) {
        LOG_WARN(
            USE_CASE_LOGGER, "nbgl_useCaseKeyboard(): layout setup failed (status=%d)\n", status);
        return;
    }

    nbgl_layoutDraw(keyboardContext.layoutCtx);
    nbgl_refreshSpecialWithPostRefresh(FULL_COLOR_CLEAN_REFRESH, POST_REFRESH_FORCE_POWER_ON);
}
#endif  // NBGL_KEYBOARD

#endif  // HAVE_SE_TOUCH
#endif  // NBGL_USE_CASE
