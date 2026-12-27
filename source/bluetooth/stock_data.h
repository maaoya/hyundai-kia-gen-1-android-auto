/* made by gen_stock.py - do not edit. Checksums of functions in the radio's Bluetooth programs, see patch.h */
enum { STOCK_PRINTS = 16 };
enum { H_BOOK, H_FOUND, H_CALLS, H_CALLNUM, H_NAME, H_NUMBER, H_SCREEN, H_SPEED, H_CONTACT, H_INFO3, H_INFO4, H_TRACK, H_PLAYING, H_RETRY, H_TRYING, H_LIST, H_SETUP, H_PRESS, H_POPUP, H_CHOOSE, H_WORDS, HOMER_PLACES,
    H_DRAW = HOMER_PLACES, H_LOOP, HOMER_ALL };
enum { B_SONG, B_TIMELINE, B_ASK, B_LINK, B_OPEN, B_PARSER, B_HANDLER, B_CARDFN, B_PROPERTY, B_AUTO, B_DEVICES, BLUE_PLACES,
    B_PRINT = BLUE_PLACES, B_DISPATCH, B_COPY, B_POST, BLUE_ALL };
#ifndef PLACES_ONLY
static const PRINT HOMER_PRINT[] = {
    {60, 0x3C080000, 0x23086F3F},           /* phone book: SetPhonebookEntry */
    {26, 0x24090064, 0x6E2FC6E6},           /* calling lists: SetCallingListEntry */
    {21, 0x00A80019, 0x1ED86841},           /* calling lists, numbers: CopyCallingListNameToKeypad */
    {49, 0x3C080000, 0x19628222},           /* page of a call */
    {63, 0x27BDFFD8, 0xE1557197},           /* speed dial: ShortCut */
    {62, 0x0C000000, 0xC9927E2C},           /* page of a contact: PhoneSaveBtn */
    {12, 0x3C080000, 0x20B9E4A0},           /* music: isTrackInfoDisplayable */
    {104, 0x27BDFFE0, 0x98C40E1B},          /* music: SetNewTrackName, SetNewAlbumName, SetNewTrackArtist */
    {17, 0x24060000, 0x129E7B4B},           /* music: requestStreamingPlay */
    {281, 0x27BDFFC8, 0x3F072787},          /* music: AVRCP_SONGINFO_IND */
    {30, 0x0C000000, 0x37A3C9AA},           /* connecting: the clock for the next attempt */
    {23, 0x27BDFFE8, 0xAD91DC54},           /* connecting: requestAutoConnection */
    {20, 0x3C090000, 0x50E2DFF5},           /* saved phones: the list opens */
    {72, 0x3C090000, 0x9217C9DD},           /* page with one button: the finger leaves the screen */
    {77, 0x27BDFFE0, 0xF89F51DB},           /* Bluetooth settings: RunCommand */
    {14, 0x27BDFFE8, 0xDF9422F0},           /* words of a button: SetButtonTextIndex */
};
static const PLACE HOMER_PLACE[] = {{0, 22, 23, 0}, {0, 0, 1, 0}, {1, 6, 7, 0}, {2, 2, 3, 8040}, {3, 0, 1, 52}, {3, 45, 46, 3472}, {4, 6, 7, 0}, {4, 16, 17, 0}, {5, 56, 57, 0}, {6, 0, 1, 0}, {6, 4, 5, 0}, {7, 5, 6, 0}, {8, 4, 5, 0}, {10, 65535, 0, 0}, {11, 4, 5, 0}, {12, 65535, 0, 0}, {12, 0, 1, 0}, {13, 65535, 0, 0}, {13, 0, 1, 0}, {14, 65535, 0, 0}, {15, 65535, 0, 0}};
static const WORD HOMER_IMPORT[] = {945 /* DrawTextW */, 859 /* DispatchMessageW */};
static const PRINT BLUE_PRINT[] = {
    {318, 0x3C040000, 0x62500B1C},          /* names of a song, time: armdMetadataHandleCfm */
    {47, 0x27BDFFC8, 0xC1B4363F},           /* asks for the time: AvrcpMetadata_GetPlayStatus */
    {40, 0x01104821, 0x892131FB},           /* is a phone connected for music: handleAvDisconnectInd */
    {30, 0x27BDFFE0, 0x7ED1A3DE},           /* contacts: InitParser */
    {6, 0x03E00008, 0xBED416E9},            /* contacts: CARD_SetUserData, SetPropHandler, SetDataHandler */
    {952, 0x27BDFBD0, 0x6BB5D854},          /* contacts: DataHandler */
    {18, 0x24110001, 0xF7BF3E64},           /* connecting: AUTO_CONNECTION_REQ */
};
static const PLACE BLUE_PLACE[] = {{0, 8, 9, 0}, {0, 299, 304, 0}, {1, 65535, 0, 0}, {1, 13, 15, 0}, {2, 4, 5, 0}, {3, 7, 8, 0}, {3, 21, 22, 0}, {5, 65535, 0, 0}, {5, 42, 43, 0}, {6, 9, 11, 0}, {6, 10, 14, 0}};
static const WORD BLUE_IMPORT[] = {545 /* NKDbgPrintfW */, 859 /* DispatchMessageW */, 2660 /* strncat_s */, 865 /* PostMessageW */};
#endif
