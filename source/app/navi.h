/* The radio's own navigation and our small program in its place (navi.c): names that the app, setup and that program share. */
#define NAVI_EXE L"\\Storage Card\\LGENavi\\eXpedi_CE.exe"                  /* what the radio starts */
#define NAVI_REAL L"\\Storage Card\\LGENavi\\eXpedi_CE.orig.exe"            /* the navigation, as long as the app is installed */
#define NAVI_NEW L"\\Storage Card\\LGENavi\\eXpedi_CE.new"
#define NAVI_OURS L"\\Storage Card\\Hyundai147\\HKNavi.exe"                 /* where setup puts ours */
#define NAVI_MARK L"HKAA-NAVI-1"                                          /* our file is recognised by this */
#define NAVI_HERE L"HKNAVI_ONE"                                           /* a mutex: ours is running */
enum { NAVI_BIG = 1000000 };                                              /* the navigation is a file of 1.5 MB. A smaller one that is not ours is something else, and is left alone */
