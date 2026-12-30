/*
 * GDI and the print spooler for the POSIX build: declared so that tputilv2/Wrttext.cpp
 * compiles, not implemented.  OpenPrinterW, GetDefaultPrinterW, CreateDCW and CreateICW fail,
 * so printing to a Windows printer reports an error; printing to a file works.
 */
#ifndef TP_POSIX_WINGDI_H
#define TP_POSIX_WINGDI_H

typedef BYTE *LPBYTE;
typedef HANDLE *LPHANDLE;
typedef void *HLOCAL;
typedef struct tagSIZE { LONG cx, cy; } SIZE, *LPSIZE;

#define LF_FACESIZE 32
typedef struct tagLOGFONTW {
	LONG lfHeight, lfWidth, lfEscapement, lfOrientation, lfWeight;
	BYTE lfItalic, lfUnderline, lfStrikeOut, lfCharSet, lfOutPrecision, lfClipPrecision, lfQuality, lfPitchAndFamily;
	WCHAR lfFaceName[LF_FACESIZE];
} LOGFONTW, LOGFONT, *LPLOGFONTW;
typedef struct tagTEXTMETRICW {
	LONG tmHeight, tmAscent, tmDescent, tmInternalLeading, tmExternalLeading, tmAveCharWidth,
	     tmMaxCharWidth, tmWeight, tmOverhang, tmDigitizedAspectX, tmDigitizedAspectY;
	WCHAR tmFirstChar, tmLastChar, tmDefaultChar, tmBreakChar;
	BYTE tmItalic, tmUnderlined, tmStruckOut, tmPitchAndFamily, tmCharSet;
} TEXTMETRICW, TEXTMETRIC, *LPTEXTMETRICW;
typedef int (*FONTENUMPROCW)(const LOGFONTW *, const TEXTMETRICW *, DWORD, LPARAM);

typedef struct _DOCINFOW { int cbSize; LPCWSTR lpszDocName, lpszOutput, lpszDatatype; DWORD fwType; } DOCINFOW, DOCINFO;
typedef struct _DOC_INFO_1W { LPWSTR pDocName, pOutputFile, pDatatype; } DOC_INFO_1W;

#define FW_NORMAL 400
#define FW_MEDIUM 500
#define FW_SEMIBOLD 600
#define FW_BOLD 700
#define ANSI_CHARSET 0
#define DEFAULT_CHARSET 1
#define OUT_DEFAULT_PRECIS 0
#define CLIP_DEFAULT_PRECIS 0
#define DEFAULT_QUALITY 0
#define DEFAULT_PITCH 0
#define FIXED_PITCH 1
#define VARIABLE_PITCH 2
#define FF_DONTCARE 0x00
#define FF_ROMAN 0x10
#define FF_SWISS 0x20
#define FF_MODERN 0x30
#define HORZRES 8
#define VERTRES 10
#define LOGPIXELSX 88
#define LOGPIXELSY 90
#define PHYSICALOFFSETX 112
#define PHYSICALOFFSETY 113
#define TRANSPARENT 1
#define OPAQUE 2
#define TA_LEFT 0
#define TA_TOP 0
#define SP_ERROR (-1)
#define ERROR_INSUFFICIENT_BUFFER 122

BOOL OpenPrinterW(LPWSTR name, LPHANDLE printer, LPVOID defaults);
BOOL ClosePrinter(HANDLE printer);
BOOL GetDefaultPrinterW(LPWSTR buf, LPDWORD size);
DWORD StartDocPrinterW(HANDLE printer, DWORD level, LPBYTE info);
#ifdef UNICODE
#define StartDocPrinter StartDocPrinterW
#else
#define StartDocPrinter StartDocPrinterA
#endif
BOOL EndDocPrinter(HANDLE printer);
BOOL StartPagePrinter(HANDLE printer);
BOOL EndPagePrinter(HANDLE printer);
BOOL WritePrinter(HANDLE printer, LPVOID buf, DWORD len, LPDWORD written);

HDC CreateDCW(LPCWSTR driver, LPCWSTR device, LPCWSTR output, const void *mode);
HDC CreateICW(LPCWSTR driver, LPCWSTR device, LPCWSTR output, const void *mode);
BOOL DeleteDC(HDC dc);
int GetDeviceCaps(HDC dc, int index);
int StartDocW(HDC dc, const DOCINFOW *info);
#ifdef UNICODE
#define StartDoc StartDocW
#else
#define StartDoc StartDocA
#endif
int EndDoc(HDC dc);
int AbortDoc(HDC dc);
int StartPage(HDC dc);
int EndPage(HDC dc);
HFONT CreateFontIndirectW(const LOGFONTW *font);
HGDIOBJ SelectObject(HDC dc, HGDIOBJ obj);
BOOL DeleteObject(HGDIOBJ obj);
int SetBkMode(HDC dc, int mode);
UINT SetTextAlign(HDC dc, UINT align);
BOOL TextOutW(HDC dc, int x, int y, LPCWSTR text, int len);
BOOL GetTextExtentPoint32W(HDC dc, LPCWSTR text, int len, LPSIZE size);
int EnumFontFamiliesExW(HDC dc, LPLOGFONTW font, FONTENUMPROCW proc, LPARAM param, DWORD flags);

#endif
