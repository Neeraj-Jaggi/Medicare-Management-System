/*
  Medicare Management System - Win32 GUI (C / MinGW-w64)
  Build: gcc medicare_project.c -o Medicare.exe -mwindows -std=c11 -Wall -Wextra -lcomctl32 -lgdi32
*/
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define APP_TITLE "Medicare Management System"
#define MAX_TEXT 160
#define TIMER_PULSE 1

#define ID_NAV_DASH  101
#define ID_NAV_PAT   102
#define ID_NAV_DOC   103
#define ID_NAV_APPT  104
#define ID_NAV_QUEUE 105

#define ID_SAVE          201
#define ID_UPDATE        202
#define ID_DELETE        203
#define ID_CLEAR         204
#define ID_SEARCH_EDIT   205
#define ID_SEARCH_BTN    206
#define ID_SORT_BTN      207
#define ID_ADD_NORMAL    208
#define ID_ADD_EMERGENCY 209
#define ID_PROCESS       210

#define ID_LIST 301
#define ID_F1   401
#define ID_F2   402
#define ID_F3   403
#define ID_F4   404
#define ID_F5   405
#define ID_PREFIX_COMBO 410
#define ID_TIME_HOUR    411
#define ID_TIME_MIN     412
#define ID_TIME_AMPM    413
#define ID_AVAIL_DAY_FROM 414
#define ID_AVAIL_DAY_TO   415
#define ID_AVAIL_TIME_FROM 416
#define ID_AVAIL_TIME_TO  417
#define ID_DASH_GRAPH   630
#define ID_BADGE_3D     631
#define ID_GLANCE_PANEL 632

typedef struct Patient {
    int id, age;
    char name[MAX_TEXT], gender[24], phone[32];
    struct Patient *next;
} Patient;

typedef struct Doctor {
    int id;
    char name[MAX_TEXT], specialty[MAX_TEXT], availability[48];
    struct Doctor *next;
} Doctor;

typedef struct Appointment {
    int id, patientId, doctorId;
    char date[32], time[32], status[32];
    struct Appointment *next;
} Appointment;

typedef struct QueueNode {
    int patientId, priority;
    struct QueueNode *next;
} QueueNode;

static Patient *patients = NULL;
static Doctor *doctors = NULL;
static Appointment *appointments = NULL;
static QueueNode *normalFront = NULL, *normalRear = NULL, *emergencyFront = NULL;

static HWND mainWnd, listBox, fields[5], prefixCombo, searchBox, heading, infoLabel, bmpBox, sortBtn;
static HWND timeHourCombo, timeMinCombo, timeAmPmCombo, dashGraphBox, badge3DBox, glanceBox;
static HWND availDayFromCombo, availDayToCombo, availTimeFromCombo, availTimeToCombo;
static HFONT hFont, hBold, hBrand, hStatLbl, hBadge3D;
static HBRUSH brBg, brSidebar, brWhite;
static HBITMAP hLogoBmp = NULL;

static int currentPage = 0;
static int fieldCount = 0;
static int pulsePhase = 0;
static int prevDateLen = 0;

/* Per-page toggle sort state: 0 = Normal (by ID), 1 = Sorted A-Z / Date-Time */
static int sortPatientAZ = 0;
static int sortDoctorAZ = 0;
static int sortApptAsc = 0;

static void copyText(char *dst, const char *src, size_t n) {
    if (!src) src = "";
    strncpy(dst, src, n - 1);
    dst[n - 1] = '\0';
}

static void trim(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == '\n' || isspace((unsigned char)s[n - 1]))) {
        s[--n] = '\0';
    }
    size_t i = 0;
    while (s[i] != '\0' && isspace((unsigned char)s[i])) {
        i++;
    }
    if (i > 0) {
        memmove(s, s + i, strlen(s + i) + 1);
    }
}

static void toLowerCopy(char *dst, const char *src, size_t n) {
    size_t i = 0;
    for (; src[i] != '\0' && i + 1 < n; i++) {
        dst[i] = (char)tolower((unsigned char)src[i]);
    }
    dst[i] = '\0';
}

static const char *effectiveSortName(const char *fullName) {
    const char *prefixes[] = { "Dr. ", "Mr. ", "Mrs. ", "Ms. " };
    if (!fullName) return "";
    for (size_t i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); i++) {
        size_t len = strlen(prefixes[i]);
        if (_strnicmp(fullName, prefixes[i], len) == 0) {
            const char *p = fullName + len;
            while (*p == ' ') p++;
            if (*p) return p;
        }
    }
    return fullName;
}

static void getText(HWND h, char *b, int n) {
    if (!h) { b[0] = '\0'; return; }
    GetWindowTextA(h, b, n);
    trim(b);
}

static int startsWithPrefix(const char *name, const char *prefix) {
    size_t pLen = strlen(prefix);
    if (pLen == 0) return 0;
    if (_strnicmp(name, prefix, pLen) != 0) return 0;
    char nextCh = name[pLen];
    return (nextCh == '\0' || isspace((unsigned char)nextCh) || nextCh == '.');
}

static void applyPrefixIfMissing(char *dst, size_t dstSize, const char *rawName, const char *prefix) {
    char clean[MAX_TEXT];
    copyText(clean, rawName, sizeof clean);
    trim(clean);
    if (!clean[0]) {
        dst[0] = '\0';
        return;
    }

    if (!prefix || !prefix[0] || _stricmp(prefix, "None") == 0) {
        copyText(dst, clean, dstSize);
        return;
    }

    char basePrefix[32];
    copyText(basePrefix, prefix, sizeof basePrefix);
    trim(basePrefix);
    size_t bLen = strlen(basePrefix);
    if (bLen > 0 && basePrefix[bLen - 1] == '.') {
        basePrefix[bLen - 1] = '\0';
    }

    if (startsWithPrefix(clean, basePrefix) || startsWithPrefix(clean, prefix)) {
        copyText(dst, clean, dstSize);
        return;
    }

    char formattedPrefix[40];
    snprintf(formattedPrefix, sizeof formattedPrefix, "%s.", basePrefix);
    if (startsWithPrefix(clean, formattedPrefix)) {
        copyText(dst, clean, dstSize);
        return;
    }

    snprintf(dst, dstSize, "%s. %s", basePrefix, clean);
}

static int isLeapYear(int y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

static int maxDaysInMonth(int y, int m) {
    static const int days[13] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1 || m > 12) return 0;
    if (m == 2 && isLeapYear(y)) return 29;
    return days[m];
}

static int isValidStrictDate(const char *s) {
    int y = 0, m = 0, d = 0;
    if (!s || strlen(s) != 10) return 0;
    for (int i = 0; i < 10; i++) {
        if (i == 4 || i == 7) {
            if (s[i] != '-') return 0;
        } else {
            if (!isdigit((unsigned char)s[i])) return 0;
        }
    }
    if (sscanf(s, "%4d-%2d-%2d", &y, &m, &d) != 3) return 0;
    if (y < 1900 || y > 2100) return 0;
    if (m < 1 || m > 12) return 0;
    int md = maxDaysInMonth(y, m);
    if (d < 1 || d > md) return 0;
    return 1;
}

static HWND makeControl(const char *cls, const char *text, DWORD style, int x, int y, int w, int h, int id) {
    HWND parent = mainWnd;
    HWND c = CreateWindowExA(
        0, cls, text, WS_CHILD | WS_VISIBLE | style,
        x, y, w, h, parent, (HMENU)(INT_PTR)id, GetModuleHandle(NULL), NULL
    );
    if (c && hFont) {
        SendMessageA(c, WM_SETFONT, (WPARAM)hFont, TRUE);
    }
    return c;
}

static void setInfo(const char *s) {
    if (infoLabel) SetWindowTextA(infoLabel, s);
}

static void freePatients(void) {
    while (patients) { Patient *t = patients; patients = patients->next; free(t); }
}

static void freeDoctors(void) {
    while (doctors) { Doctor *t = doctors; doctors = doctors->next; free(t); }
}

static void freeAppointments(void) {
    while (appointments) { Appointment *t = appointments; appointments = appointments->next; free(t); }
}

static void freeQueues(void) {
    while (emergencyFront) { QueueNode *t = emergencyFront; emergencyFront = t->next; free(t); }
    while (normalFront) { QueueNode *t = normalFront; normalFront = t->next; free(t); }
    normalRear = NULL;
}

static Patient *findPatient(int id) {
    for (Patient *p = patients; p; p = p->next) if (p->id == id) return p;
    return NULL;
}

static Doctor *findDoctor(int id) {
    for (Doctor *p = doctors; p; p = p->next) if (p->id == id) return p;
    return NULL;
}

static int nextPatientId(void) {
    int m = 0;
    for (Patient *p = patients; p; p = p->next) if (p->id > m) m = p->id;
    return m + 1;
}

static int nextDoctorId(void) {
    int m = 0;
    for (Doctor *p = doctors; p; p = p->next) if (p->id > m) m = p->id;
    return m + 1;
}

static int nextAppointmentId(void) {
    int m = 0;
    for (Appointment *p = appointments; p; p = p->next) if (p->id > m) m = p->id;
    return m + 1;
}

/* Returns: 0 = No conflict, 1 = Doctor busy, 2 = Patient busy, 3 = Both busy */
static int hasAppointmentConflict(int patientId, int doctorId, const char *date, const char *time, int excludeApptId) {
    int doctorBusy = 0;
    int patientBusy = 0;

    for (Appointment *a = appointments; a != NULL; a = a->next) {
        if (excludeApptId > 0 && a->id == excludeApptId) continue;
        if (_stricmp(a->date, date) == 0 && _stricmp(a->time, time) == 0) {
            if (a->doctorId == doctorId) {
                doctorBusy = 1;
            }
            if (a->patientId == patientId) {
                patientBusy = 1;
            }
        }
    }

    if (doctorBusy && patientBusy) return 3;
    if (doctorBusy) return 1;
    if (patientBusy) return 2;
    return 0;
}

static void saveData(void) {
    FILE *f = fopen("patients.dat", "w");
    if (f) {
        for (Patient *p = patients; p; p = p->next) {
            fprintf(f, "%d|%s|%d|%s|%s\n", p->id, p->name, p->age, p->gender, p->phone);
        }
        fclose(f);
    }

    f = fopen("doctors.dat", "w");
    if (f) {
        for (Doctor *d = doctors; d; d = d->next) {
            fprintf(f, "%d|%s|%s|%s\n", d->id, d->name, d->specialty, d->availability);
        }
        fclose(f);
    }

    f = fopen("appointments.dat", "w");
    if (f) {
        for (Appointment *a = appointments; a; a = a->next) {
            fprintf(f, "%d|%d|%d|%s|%s|%s\n", a->id, a->patientId, a->doctorId, a->date, a->time, a->status);
        }
        fclose(f);
    }

    f = fopen("queues.dat", "w");
    if (f) {
        for (QueueNode *q = emergencyFront; q; q = q->next) fprintf(f, "E|%d\n", q->patientId);
        for (QueueNode *q = normalFront; q; q = q->next) fprintf(f, "N|%d\n", q->patientId);
        fclose(f);
    }
}

static void loadData(void) {
    FILE *f;
    char line[600], *t;

    Patient *pTail = NULL;
    f = fopen("patients.dat", "r");
    if (f) {
        while (fgets(line, sizeof line, f)) {
            Patient *p = calloc(1, sizeof *p);
            if (!p) break;
            t = strtok(line, "|\n"); if (!t) { free(p); continue; } p->id = atoi(t);
            t = strtok(NULL, "|\n"); copyText(p->name, t, MAX_TEXT);
            t = strtok(NULL, "|\n"); p->age = t ? atoi(t) : 0;
            t = strtok(NULL, "|\n"); copyText(p->gender, t, 24);
            t = strtok(NULL, "|\n"); copyText(p->phone, t, 32);
            if (!patients) patients = pTail = p;
            else { pTail->next = p; pTail = p; }
        }
        fclose(f);
    }

    Doctor *dTail = NULL;
    f = fopen("doctors.dat", "r");
    if (f) {
        while (fgets(line, sizeof line, f)) {
            Doctor *d = calloc(1, sizeof *d);
            if (!d) break;
            t = strtok(line, "|\n"); if (!t) { free(d); continue; } d->id = atoi(t);
            t = strtok(NULL, "|\n"); copyText(d->name, t, MAX_TEXT);
            t = strtok(NULL, "|\n"); copyText(d->specialty, t, MAX_TEXT);
            t = strtok(NULL, "|\n"); copyText(d->availability, t, 48);
            if (!doctors) doctors = dTail = d;
            else { dTail->next = d; dTail = d; }
        }
        fclose(f);
    }

    Appointment *aTail = NULL;
    f = fopen("appointments.dat", "r");
    if (f) {
        while (fgets(line, sizeof line, f)) {
            Appointment *a = calloc(1, sizeof *a);
            if (!a) break;
            t = strtok(line, "|\n"); if (!t) { free(a); continue; } a->id = atoi(t);
            t = strtok(NULL, "|\n"); a->patientId = t ? atoi(t) : 0;
            t = strtok(NULL, "|\n"); a->doctorId = t ? atoi(t) : 0;
            t = strtok(NULL, "|\n"); copyText(a->date, t, 32);
            t = strtok(NULL, "|\n"); copyText(a->time, t, 32);
            t = strtok(NULL, "|\n"); copyText(a->status, t, 32);
            if (!appointments) appointments = aTail = a;
            else { aTail->next = a; aTail = a; }
        }
        fclose(f);
    }

    QueueNode *eTail = NULL;
    f = fopen("queues.dat", "r");
    if (f) {
        while (fgets(line, sizeof line, f)) {
            char kind = 0;
            int id = 0;
            if (sscanf(line, "%c|%d", &kind, &id) != 2) continue;
            QueueNode *q = calloc(1, sizeof *q);
            if (!q) break;
            q->patientId = id;
            if (kind == 'E') {
                q->priority = 1;
                if (!emergencyFront) emergencyFront = eTail = q;
                else { eTail->next = q; eTail = q; }
            } else {
                if (normalRear) normalRear->next = q;
                else normalFront = q;
                normalRear = q;
            }
        }
        fclose(f);
    }
}

static int countPatients(void) { int n = 0; for (Patient *p = patients; p; p = p->next) n++; return n; }
static int countDoctors(void) { int n = 0; for (Doctor *p = doctors; p; p = p->next) n++; return n; }
static int countAppointments(void) { int n = 0; for (Appointment *p = appointments; p; p = p->next) n++; return n; }
static int countQueue(QueueNode *q) { int n = 0; for (; q; q = q->next) n++; return n; }

static void selectComboValue(HWND combo, const char *val) {
    if (!combo || !val) return;
    int idx = (int)SendMessageA(combo, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)val);
    if (idx != CB_ERR) {
        SendMessageA(combo, CB_SETCURSEL, idx, 0);
    }
}

static void initDoctorAvailabilityPicker(HWND parent) {
    static const char *days[7] = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" };
    static const char *slots[17] = {
        "06:00 AM", "07:00 AM", "08:00 AM", "09:00 AM", "10:00 AM", "11:00 AM",
        "12:00 PM", "01:00 PM", "02:00 PM", "03:00 PM", "04:00 PM", "05:00 PM",
        "06:00 PM", "07:00 PM", "08:00 PM", "09:00 PM", "10:00 PM"
    };
    int y = 68 + 2 * 42;

    availDayFromCombo = CreateWindowExA(
        0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        410, y, 56, 150, parent, (HMENU)(INT_PTR)ID_AVAIL_DAY_FROM, GetModuleHandle(NULL), NULL
    );
    makeControl("STATIC", "to", SS_CENTER, 466, y + 3, 18, 20, 520);
    availDayToCombo = CreateWindowExA(
        0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        484, y, 56, 150, parent, (HMENU)(INT_PTR)ID_AVAIL_DAY_TO, GetModuleHandle(NULL), NULL
    );

    int y2 = y + 32;
    availTimeFromCombo = CreateWindowExA(
        0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        410, y2, 92, 180, parent, (HMENU)(INT_PTR)ID_AVAIL_TIME_FROM, GetModuleHandle(NULL), NULL
    );
    makeControl("STATIC", "to", SS_CENTER, 502, y2 + 3, 18, 20, 521);
    availTimeToCombo = CreateWindowExA(
        0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        520, y2, 92, 180, parent, (HMENU)(INT_PTR)ID_AVAIL_TIME_TO, GetModuleHandle(NULL), NULL
    );

    if (hFont) {
        SendMessageA(availDayFromCombo, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessageA(availDayToCombo, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessageA(availTimeFromCombo, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessageA(availTimeToCombo, WM_SETFONT, (WPARAM)hFont, TRUE);
    }

    for (int i = 0; i < 7; i++) {
        SendMessageA(availDayFromCombo, CB_ADDSTRING, 0, (LPARAM)days[i]);
        SendMessageA(availDayToCombo, CB_ADDSTRING, 0, (LPARAM)days[i]);
    }
    for (int i = 0; i < 17; i++) {
        SendMessageA(availTimeFromCombo, CB_ADDSTRING, 0, (LPARAM)slots[i]);
        SendMessageA(availTimeToCombo, CB_ADDSTRING, 0, (LPARAM)slots[i]);
    }

    SendMessageA(availDayFromCombo, CB_SETCURSEL, 0, 0);  /* Mon */
    SendMessageA(availDayToCombo, CB_SETCURSEL, 4, 0);    /* Fri */
    SendMessageA(availTimeFromCombo, CB_SETCURSEL, 3, 0); /* 09:00 AM */
    SendMessageA(availTimeToCombo, CB_SETCURSEL, 11, 0); /* 05:00 PM */
}

static void getFormattedDoctorAvailability(char *dst, size_t n) {
    char d1[16] = "Mon", d2[16] = "Fri", t1[24] = "09:00 AM", t2[24] = "05:00 PM";
    if (availDayFromCombo)  getText(availDayFromCombo, d1, sizeof d1);
    if (availDayToCombo)    getText(availDayToCombo, d2, sizeof d2);
    if (availTimeFromCombo) getText(availTimeFromCombo, t1, sizeof t1);
    if (availTimeToCombo)   getText(availTimeToCombo, t2, sizeof t2);
    snprintf(dst, n, "%s-%s | %s - %s", d1, d2, t1, t2);
}

static void setDoctorAvailabilityFromString(const char *availStr) {
    char d1[16] = "Mon", d2[16] = "Fri", t1[24] = "09:00 AM", t2[24] = "05:00 PM";
    if (!availDayFromCombo || !availDayToCombo || !availTimeFromCombo || !availTimeToCombo) return;

    if (availStr && sscanf(availStr, "%15[^-]-%15[^|] | %23[^-] - %23[^\n]", d1, d2, t1, t2) == 4) {
        trim(d1); trim(d2); trim(t1); trim(t2);
        selectComboValue(availDayFromCombo, d1);
        selectComboValue(availDayToCombo, d2);
        selectComboValue(availTimeFromCombo, t1);
        selectComboValue(availTimeToCombo, t2);
    } else {
        SendMessageA(availDayFromCombo, CB_SETCURSEL, 0, 0);
        SendMessageA(availDayToCombo, CB_SETCURSEL, 4, 0);
        SendMessageA(availTimeFromCombo, CB_SETCURSEL, 3, 0);
        SendMessageA(availTimeToCombo, CB_SETCURSEL, 11, 0);
    }
}

static void initAppointmentTimePicker(HWND parent) {
    static const char *hours[12] = {
        "01", "02", "03", "04", "05", "06",
        "07", "08", "09", "10", "11", "12"
    };
    static const char *mins[4] = { "00", "15", "30", "45" };

    timeHourCombo = CreateWindowExA(
        0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        410, 68 + 3 * 42, 68, 170, parent, (HMENU)(INT_PTR)ID_TIME_HOUR, GetModuleHandle(NULL), NULL
    );
    timeMinCombo = CreateWindowExA(
        0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        485, 68 + 3 * 42, 68, 150, parent, (HMENU)(INT_PTR)ID_TIME_MIN, GetModuleHandle(NULL), NULL
    );
    timeAmPmCombo = CreateWindowExA(
        0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        560, 68 + 3 * 42, 70, 120, parent, (HMENU)(INT_PTR)ID_TIME_AMPM, GetModuleHandle(NULL), NULL
    );

    if (hFont) {
        SendMessageA(timeHourCombo, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessageA(timeMinCombo, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessageA(timeAmPmCombo, WM_SETFONT, (WPARAM)hFont, TRUE);
    }

    for (int i = 0; i < 12; i++) SendMessageA(timeHourCombo, CB_ADDSTRING, 0, (LPARAM)hours[i]);
    for (int i = 0; i < 4; i++)  SendMessageA(timeMinCombo, CB_ADDSTRING, 0, (LPARAM)mins[i]);
    SendMessageA(timeAmPmCombo, CB_ADDSTRING, 0, (LPARAM)"AM");
    SendMessageA(timeAmPmCombo, CB_ADDSTRING, 0, (LPARAM)"PM");

    SendMessageA(timeHourCombo, CB_SETCURSEL, 8, 0);
    SendMessageA(timeMinCombo, CB_SETCURSEL, 0, 0);
    SendMessageA(timeAmPmCombo, CB_SETCURSEL, 0, 0);
}

static void getFormattedTimePicker(char *dst, size_t n) {
    char hh[16] = "09", mm[16] = "00", ap[16] = "AM";
    if (timeHourCombo) getText(timeHourCombo, hh, sizeof hh);
    if (timeMinCombo)  getText(timeMinCombo, mm, sizeof mm);
    if (timeAmPmCombo) getText(timeAmPmCombo, ap, sizeof ap);
    snprintf(dst, n, "%s:%s %s", hh, mm, ap);
}

static void setAppointmentTimePickerFromString(const char *timeStr) {
    int h = 9, m = 0;
    char ap[8] = "AM";
    char hBuf[8], mBuf[8];
    if (!timeHourCombo || !timeMinCombo || !timeAmPmCombo) return;

    if (timeStr && sscanf(timeStr, "%d:%d %7s", &h, &m, ap) >= 2) {
        if (h < 1 || h > 12) h = 9;
        if (m != 0 && m != 15 && m != 30 && m != 45) m = 0;
        if (_stricmp(ap, "PM") != 0) copyText(ap, "AM", sizeof ap);
        else copyText(ap, "PM", sizeof ap);

        snprintf(hBuf, sizeof hBuf, "%02d", h);
        snprintf(mBuf, sizeof mBuf, "%02d", m);
        selectComboValue(timeHourCombo, hBuf);
        selectComboValue(timeMinCombo, mBuf);
        selectComboValue(timeAmPmCombo, ap);
    } else {
        SendMessageA(timeHourCombo, CB_SETCURSEL, 8, 0);
        SendMessageA(timeMinCombo, CB_SETCURSEL, 0, 0);
        SendMessageA(timeAmPmCombo, CB_SETCURSEL, 0, 0);
    }
}

static void draw3DBadge(HDC hdc, RECT rc, const char *label) {
    RECT shadow = rc;
    OffsetRect(&shadow, 2, 3);

    HBRUSH brShadow = CreateSolidBrush(RGB(15, 28, 48));
    HBRUSH brFace   = CreateSolidBrush(RGB(25, 92, 168));
    HPEN penHi      = CreatePen(PS_SOLID, 1, RGB(120, 195, 255));
    HPEN penLo      = CreatePen(PS_SOLID, 1, RGB(12, 42, 82));

    FillRect(hdc, &shadow, brShadow);
    FillRect(hdc, &rc, brFace);

    HGDIOBJ oldPen = SelectObject(hdc, penHi);
    MoveToEx(hdc, rc.left, rc.bottom - 1, NULL);
    LineTo(hdc, rc.left, rc.top);
    LineTo(hdc, rc.right - 1, rc.top);

    SelectObject(hdc, penLo);
    LineTo(hdc, rc.right - 1, rc.bottom - 1);
    LineTo(hdc, rc.left, rc.bottom - 1);

    int cx = rc.left + 18, cy = (rc.top + rc.bottom) / 2;
    HBRUSH brCross = CreateSolidBrush(RGB(255, 255, 255));
    RECT vBar = { cx - 2, cy - 7, cx + 3, cy + 8 };
    RECT hBar = { cx - 7, cy - 2, cx + 8, cy + 3 };
    FillRect(hdc, &vBar, brCross);
    FillRect(hdc, &hBar, brCross);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));
    HGDIOBJ oldFont = hBadge3D ? SelectObject(hdc, hBadge3D) : NULL;
    RECT textRc = { rc.left + 32, rc.top, rc.right - 8, rc.bottom };
    DrawTextA(hdc, label, -1, &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    if (oldFont) SelectObject(hdc, oldFont);
    SelectObject(hdc, oldPen);
    DeleteObject(brCross);
    DeleteObject(penHi);
    DeleteObject(penLo);
    DeleteObject(brFace);
    DeleteObject(brShadow);
}

static void drawDashboardGraph(HDC hdc, RECT rc) {
    HBRUSH brCard = CreateSolidBrush(RGB(255, 255, 255));
    HPEN penBorder = CreatePen(PS_SOLID, 1, RGB(205, 216, 230));
    HPEN penAxis = CreatePen(PS_SOLID, 1, RGB(170, 184, 202));

    FillRect(hdc, &rc, brCard);
    HGDIOBJ oldPen = SelectObject(hdc, penBorder);
    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(24, 34, 48));
    HGDIOBJ oldFont = hStatLbl ? SelectObject(hdc, hStatLbl) : NULL;
    RECT hdr = { rc.left + 16, rc.top + 10, rc.right - 16, rc.top + 34 };
    DrawTextA(hdc, "Live Facility Activity Chart", -1, &hdr, DT_LEFT | DT_SINGLELINE);

    int vals[4] = {
        countPatients(),
        countDoctors(),
        countAppointments(),
        countQueue(normalFront) + countQueue(emergencyFront)
    };
    const char *names[4] = { "Patients", "Doctors", "Appts", "Queue" };
    COLORREF colors[4] = {
        RGB(37, 99, 235),
        RGB(14, 159, 110),
        RGB(217, 119, 6),
        RGB(220, 38, 38)
    };

    int maxVal = 1;
    for (int i = 0; i < 4; i++) if (vals[i] > maxVal) maxVal = vals[i];

    int baseY = rc.bottom - 38;
    int topY  = rc.top + 52;
    int plotH = (baseY - topY) > 20 ? (baseY - topY) : 20;

    SelectObject(hdc, penAxis);
    MoveToEx(hdc, rc.left + 16, baseY, NULL);
    LineTo(hdc, rc.right - 16, baseY);

    if (hFont) SelectObject(hdc, hFont);
    int usableW = rc.right - rc.left - 48;
    int colW = usableW / 4;

    for (int i = 0; i < 4; i++) {
        int barW = colW > 36 ? 34 : (colW - 10);
        if (barW < 14) barW = 14;
        int barH = (vals[i] * plotH) / maxVal;
        if (vals[i] > 0 && barH < 8) barH = 8;

        int bx = rc.left + 24 + i * colW + (colW - barW) / 2;
        int by = baseY - barH;

        RECT sideRc = { bx + barW, by - 3, bx + barW + 5, baseY - 3 };
        HBRUSH brSide = CreateSolidBrush(RGB(185, 198, 214));
        FillRect(hdc, &sideRc, brSide);
        DeleteObject(brSide);

        RECT barRc = { bx, by, bx + barW, baseY };
        HBRUSH brBar = CreateSolidBrush(colors[i]);
        FillRect(hdc, &barRc, brBar);
        DeleteObject(brBar);

        char numBuf[16];
        snprintf(numBuf, sizeof numBuf, "%d", vals[i]);
        RECT valRc = { bx - 8, by - 20, bx + barW + 12, by - 2 };
        DrawTextA(hdc, numBuf, -1, &valRc, DT_CENTER | DT_SINGLELINE);

        RECT lblRc = { rc.left + 24 + i * colW, baseY + 6, rc.left + 24 + (i + 1) * colW, rc.bottom - 6 };
        DrawTextA(hdc, names[i], -1, &lblRc, DT_CENTER | DT_SINGLELINE);
    }

    if (oldFont) SelectObject(hdc, oldFont);
    SelectObject(hdc, oldPen);
    DeleteObject(penAxis);
    DeleteObject(penBorder);
    DeleteObject(brCard);
}

static void drawDoctorCrossGraphic(HDC hdc, RECT box) {
    HBRUSH brTile = CreateSolidBrush(RGB(227, 239, 255));
    HPEN penTile = CreatePen(PS_SOLID, 1, RGB(178, 206, 242));
    FillRect(hdc, &box, brTile);

    HGDIOBJ oldPen = SelectObject(hdc, penTile);
    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, box.left, box.top, box.right, box.bottom);

    int cx = box.right - 22, cy = box.top + 22;
    HBRUSH brCross = CreateSolidBrush(RGB(25, 92, 168));
    RECT vCross = { cx - 3, cy - 9, cx + 4, cy + 10 };
    RECT hCross = { cx - 9, cy - 3, cx + 10, cy + 4 };
    FillRect(hdc, &vCross, brCross);
    FillRect(hdc, &hCross, brCross);

    int dx = box.left + (box.right - box.left) / 2 - 4;
    int headTop = box.top + 20;
    HBRUSH brCoat = CreateSolidBrush(RGB(255, 255, 255));
    HBRUSH brSkin = CreateSolidBrush(RGB(30, 64, 112));
    HPEN penNavy = CreatePen(PS_SOLID, 1, RGB(27, 46, 74));

    SelectObject(hdc, penNavy);
    SelectObject(hdc, brSkin);
    Ellipse(hdc, dx - 11, headTop, dx + 11, headTop + 22);

    SelectObject(hdc, brCoat);
    POINT coatPts[4] = {
        { dx - 22, box.bottom - 14 },
        { dx - 14, headTop + 25 },
        { dx + 14, headTop + 25 },
        { dx + 22, box.bottom - 14 }
    };
    Polygon(hdc, coatPts, 4);

    HPEN penScope = CreatePen(PS_SOLID, 2, RGB(25, 92, 168));
    SelectObject(hdc, penScope);
    MoveToEx(hdc, dx - 7, headTop + 27, NULL);
    LineTo(hdc, dx - 5, headTop + 39);
    LineTo(hdc, dx + 5, headTop + 39);
    LineTo(hdc, dx + 7, headTop + 27);

    SelectObject(hdc, oldPen);
    DeleteObject(penScope);
    DeleteObject(penNavy);
    DeleteObject(brSkin);
    DeleteObject(brCoat);
    DeleteObject(brCross);
    DeleteObject(penTile);
    DeleteObject(brTile);
}

static void drawHospitalAtAGlance(HDC hdc, RECT rc) {
    HBRUSH brPanel = CreateSolidBrush(RGB(255, 255, 255));
    HPEN penBorder = CreatePen(PS_SOLID, 1, RGB(205, 218, 234));
    FillRect(hdc, &rc, brPanel);

    HGDIOBJ oldPen = SelectObject(hdc, penBorder);
    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, rc.left, rc.top, rc.right, rc.bottom);

    RECT topStrip = { rc.left + 1, rc.top + 1, rc.right - 1, rc.top + 5 };
    HBRUSH brAccent = CreateSolidBrush(RGB(25, 92, 168));
    FillRect(hdc, &topStrip, brAccent);

    SetBkMode(hdc, TRANSPARENT);
    HGDIOBJ oldFont = hStatLbl ? SelectObject(hdc, hStatLbl) : NULL;
    SetTextColor(hdc, RGB(24, 34, 48));
    RECT titleRc = { rc.left + 16, rc.top + 12, rc.right - 165, rc.top + 36 };
    DrawTextA(hdc, "Hospital at a Glance", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    RECT pillRc = { rc.right - 160, rc.top + 12, rc.right - 16, rc.top + 36 };
    HBRUSH brPill = CreateSolidBrush(RGB(236, 253, 245));
    HPEN penPill = CreatePen(PS_SOLID, 1, RGB(110, 231, 183));
    FillRect(hdc, &pillRc, brPill);
    SelectObject(hdc, penPill);
    Rectangle(hdc, pillRc.left, pillRc.top, pillRc.right, pillRc.bottom);

    HBRUSH brDot = CreateSolidBrush(RGB(16, 185, 129));
    SelectObject(hdc, GetStockObject(NULL_PEN));
    SelectObject(hdc, brDot);
    Ellipse(hdc, pillRc.left + 8, pillRc.top + 8, pillRc.left + 16, pillRc.top + 16);

    if (hFont) SelectObject(hdc, hFont);
    SetTextColor(hdc, RGB(6, 95, 70));
    RECT statusTxt = { pillRc.left + 21, pillRc.top, pillRc.right - 4, pillRc.bottom };
    DrawTextA(hdc, "System Operational", -1, &statusTxt, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    int contentTop = rc.top + 46;
    int contentBottom = rc.bottom - 14;
    int gfxW = 108;
    if ((rc.right - rc.left) < 430) gfxW = 88;
    RECT gfxRc = { rc.left + 16, contentTop, rc.left + 16 + gfxW, contentBottom };
    drawDoctorCrossGraphic(hdc, gfxRc);

    int gridLeft = gfxRc.right + 12;
    int gridRight = rc.right - 16;
    int gapX = 10, gapY = 10;
    int cardW = (gridRight - gridLeft - gapX) / 2;
    int cardH = (contentBottom - contentTop - gapY) / 2;
    if (cardW < 60) cardW = 60;
    if (cardH < 36) cardH = 36;

    const char *cardTitles[4] = {
        "Registered Patients",
        "Registered Doctors",
        "Total Appointments",
        "Waiting Queue"
    };
    int cardVals[4] = {
        countPatients(),
        countDoctors(),
        countAppointments(),
        countQueue(normalFront) + countQueue(emergencyFront)
    };
    COLORREF badgeCols[4] = {
        RGB(25, 92, 168),
        RGB(14, 116, 144),
        RGB(37, 99, 235),
        RGB(2, 132, 199)
    };

    HBRUSH brCardBg = CreateSolidBrush(RGB(247, 250, 255));
    HPEN penCardBorder = CreatePen(PS_SOLID, 1, RGB(214, 226, 242));

    for (int i = 0; i < 4; i++) {
        int col = i % 2;
        int row = i / 2;
        RECT cRc = {
            gridLeft + col * (cardW + gapX),
            contentTop + row * (cardH + gapY),
            gridLeft + col * (cardW + gapX) + cardW,
            contentTop + row * (cardH + gapY) + cardH
        };
        FillRect(hdc, &cRc, brCardBg);
        SelectObject(hdc, penCardBorder);
        SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, cRc.left, cRc.top, cRc.right, cRc.bottom);

        RECT icoRc = { cRc.left + 10, cRc.top + 10, cRc.left + 16, cRc.bottom - 10 };
        HBRUSH brIco = CreateSolidBrush(badgeCols[i]);
        FillRect(hdc, &icoRc, brIco);
        DeleteObject(brIco);

        if (hFont) SelectObject(hdc, hFont);
        SetTextColor(hdc, RGB(71, 85, 105));
        RECT lblRc = { cRc.left + 24, cRc.top + 6, cRc.right - 8, cRc.top + 24 };
        DrawTextA(hdc, cardTitles[i], -1, &lblRc, DT_LEFT | DT_SINGLELINE);

        if (hStatLbl) SelectObject(hdc, hStatLbl);
        SetTextColor(hdc, RGB(15, 23, 42));
        char numStr[24];
        snprintf(numStr, sizeof numStr, "%d", cardVals[i]);
        RECT valRc = { cRc.left + 24, cRc.top + 24, cRc.right - 8, cRc.bottom - 4 };
        DrawTextA(hdc, numStr, -1, &valRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    if (oldFont) SelectObject(hdc, oldFont);
    SelectObject(hdc, oldPen);
    DeleteObject(penCardBorder);
    DeleteObject(brCardBg);
    DeleteObject(brDot);
    DeleteObject(penPill);
    DeleteObject(brPill);
    DeleteObject(brAccent);
    DeleteObject(penBorder);
    DeleteObject(brPanel);
}

static LRESULT CALLBACK Badge3DProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        draw3DBadge(hdc, rc, "MEDICARE SUITE");
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static LRESULT CALLBACK DashGraphProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        drawDashboardGraph(hdc, rc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static LRESULT CALLBACK GlancePanelProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        drawHospitalAtAGlance(hdc, rc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static void registerVisualClasses(void) {
    WNDCLASSEXA wc = {0};
    wc.cbSize = sizeof wc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);

    wc.lpfnWndProc = Badge3DProc;
    wc.lpszClassName = "Medicare3DBadgeClass";
    RegisterClassExA(&wc);

    wc.lpfnWndProc = DashGraphProc;
    wc.lpszClassName = "MedicareDashGraphClass";
    RegisterClassExA(&wc);

    wc.lpfnWndProc = GlancePanelProc;
    wc.lpszClassName = "MedicareGlanceClass";
    RegisterClassExA(&wc);
}

static void updateSortButtonLabel(void) {
    if (!sortBtn) return;
    if (currentPage == 1) {
        SetWindowTextA(sortBtn, sortPatientAZ ? "Sort: A-Z (ON)" : "Sort: Normal");
    } else if (currentPage == 2) {
        SetWindowTextA(sortBtn, sortDoctorAZ ? "Sort: A-Z (ON)" : "Sort: Normal");
    } else if (currentPage == 3) {
        SetWindowTextA(sortBtn, sortApptAsc ? "Sort: Date (ON)" : "Sort: Normal");
    }
}

static void applyListOrder(void) {
    int swapped;

    if (currentPage == 1 && patients) {
        do {
            swapped = 0;
            for (Patient *p = patients; p && p->next; p = p->next) {
                int cmp = sortPatientAZ
                          ? _stricmp(effectiveSortName(p->name), effectiveSortName(p->next->name))
                          : (p->id - p->next->id);
                if (cmp > 0) {
                    int id = p->id, age = p->age;
                    char name[MAX_TEXT], gender[24], phone[32];
                    copyText(name, p->name, sizeof name);
                    copyText(gender, p->gender, sizeof gender);
                    copyText(phone, p->phone, sizeof phone);

                    p->id = p->next->id; p->age = p->next->age;
                    copyText(p->name, p->next->name, sizeof p->name);
                    copyText(p->gender, p->next->gender, sizeof p->gender);
                    copyText(p->phone, p->next->phone, sizeof p->phone);

                    p->next->id = id; p->next->age = age;
                    copyText(p->next->name, name, sizeof p->next->name);
                    copyText(p->next->gender, gender, sizeof p->next->gender);
                    copyText(p->next->phone, phone, sizeof p->next->phone);
                    swapped = 1;
                }
            }
        } while (swapped);
    } else if (currentPage == 2 && doctors) {
        do {
            swapped = 0;
            for (Doctor *d = doctors; d && d->next; d = d->next) {
                int cmp = sortDoctorAZ
                          ? _stricmp(effectiveSortName(d->name), effectiveSortName(d->next->name))
                          : (d->id - d->next->id);
                if (cmp > 0) {
                    int id = d->id;
                    char name[MAX_TEXT], spec[MAX_TEXT], avail[48];
                    copyText(name, d->name, sizeof name);
                    copyText(spec, d->specialty, sizeof spec);
                    copyText(avail, d->availability, sizeof avail);

                    d->id = d->next->id;
                    copyText(d->name, d->next->name, sizeof d->name);
                    copyText(d->specialty, d->next->specialty, sizeof d->specialty);
                    copyText(d->availability, d->next->availability, sizeof d->availability);

                    d->next->id = id;
                    copyText(d->next->name, name, sizeof d->next->name);
                    copyText(d->next->specialty, spec, sizeof d->next->specialty);
                    copyText(d->next->availability, avail, sizeof d->next->availability);
                    swapped = 1;
                }
            }
        } while (swapped);
    } else if (currentPage == 3 && appointments) {
        do {
            swapped = 0;
            for (Appointment *a = appointments; a && a->next; a = a->next) {
                int cmp = 0;
                if (sortApptAsc) {
                    cmp = strcmp(a->date, a->next->date);
                    if (cmp == 0) cmp = strcmp(a->time, a->next->time);
                    if (cmp == 0) cmp = a->id - a->next->id;
                } else {
                    cmp = a->id - a->next->id;
                }
                if (cmp > 0) {
                    int id = a->id, pid = a->patientId, did = a->doctorId;
                    char date[32], timeStr[32], status[32];
                    copyText(date, a->date, sizeof date);
                    copyText(timeStr, a->time, sizeof timeStr);
                    copyText(status, a->status, sizeof status);

                    a->id = a->next->id; a->patientId = a->next->patientId; a->doctorId = a->next->doctorId;
                    copyText(a->date, a->next->date, sizeof a->date);
                    copyText(a->time, a->next->time, sizeof a->time);
                    copyText(a->status, a->next->status, sizeof a->status);

                    a->next->id = id; a->next->patientId = pid; a->next->doctorId = did;
                    copyText(a->next->date, date, sizeof a->next->date);
                    copyText(a->next->time, timeStr, sizeof a->next->time);
                    copyText(a->next->status, status, sizeof a->next->status);
                    swapped = 1;
                }
            }
        } while (swapped);
    }
}

static void addListLine(const char *s) {
    if (listBox) SendMessageA(listBox, LB_ADDSTRING, 0, (LPARAM)s);
}

static void refreshList(void) {
    char b[500];
    if (!listBox) return;

    applyListOrder();
    SendMessageA(listBox, LB_RESETCONTENT, 0, 0);

    if (currentPage == 1) {
        for (Patient *p = patients; p; p = p->next) {
            snprintf(b, sizeof b, "ID:%d | %s | Age:%d | %s | %s", p->id, p->name, p->age, p->gender, p->phone);
            addListLine(b);
        }
    } else if (currentPage == 2) {
        for (Doctor *d = doctors; d; d = d->next) {
            snprintf(b, sizeof b, "ID:%d | %s | %s | %s", d->id, d->name, d->specialty, d->availability);
            addListLine(b);
        }
    } else if (currentPage == 3) {
        for (Appointment *a = appointments; a; a = a->next) {
            snprintf(b, sizeof b, "ID:%d | Patient:%d | Doctor:%d | %s %s | %s",
                     a->id, a->patientId, a->doctorId, a->date, a->time, a->status);
            addListLine(b);
        }
    } else if (currentPage == 4) {
        for (QueueNode *q = emergencyFront; q; q = q->next) {
            snprintf(b, sizeof b, "EMERGENCY | Patient ID:%d", q->patientId);
            addListLine(b);
        }
        for (QueueNode *q = normalFront; q; q = q->next) {
            snprintf(b, sizeof b, "NORMAL | Patient ID:%d", q->patientId);
            addListLine(b);
        }
    }
}

static void toggleSort(void) {
    if (currentPage == 1) {
        sortPatientAZ = !sortPatientAZ;
        refreshList();
        updateSortButtonLabel();
        setInfo(sortPatientAZ ? "Patients sorted A-Z." : "Patients restored to normal order.");
    } else if (currentPage == 2) {
        sortDoctorAZ = !sortDoctorAZ;
        refreshList();
        updateSortButtonLabel();
        setInfo(sortDoctorAZ ? "Doctors sorted A-Z." : "Doctors restored to normal order.");
    } else if (currentPage == 3) {
        sortApptAsc = !sortApptAsc;
        refreshList();
        updateSortButtonLabel();
        setInfo(sortApptAsc ? "Appointments sorted by Date & Time." : "Appointments restored to normal order.");
    }
}

static void clearFields(void) {
    prevDateLen = 0;
    for (int i = 0; i < 5; i++) {
        if (fields[i]) {
            char cls[64];
            GetClassNameA(fields[i], cls, sizeof cls);
            if (_stricmp(cls, "COMBOBOX") == 0) {
                SendMessageA(fields[i], CB_SETCURSEL, 0, 0);
            } else {
                SetWindowTextA(fields[i], "");
            }
        }
    }
    if (prefixCombo) {
        SendMessageA(prefixCombo, CB_SETCURSEL, 0, 0);
    }
    if (timeHourCombo && timeMinCombo && timeAmPmCombo) {
        SendMessageA(timeHourCombo, CB_SETCURSEL, 8, 0);
        SendMessageA(timeMinCombo, CB_SETCURSEL, 0, 0);
        SendMessageA(timeAmPmCombo, CB_SETCURSEL, 0, 0);
    }
    if (availDayFromCombo && availDayToCombo && availTimeFromCombo && availTimeToCombo) {
        SendMessageA(availDayFromCombo, CB_SETCURSEL, 0, 0);
        SendMessageA(availDayToCombo, CB_SETCURSEL, 4, 0);
        SendMessageA(availTimeFromCombo, CB_SETCURSEL, 3, 0);
        SendMessageA(availTimeToCombo, CB_SETCURSEL, 11, 0);
    }
}

static void destroyIfExists(int id) {
    if (!mainWnd) return;
    HWND h = GetDlgItem(mainWnd, id);
    if (h) DestroyWindow(h);
}

static void cleanupDashboardVisuals(void) {
    if (bmpBox) {
        SendMessageA(bmpBox, STM_SETIMAGE, IMAGE_BITMAP, 0);
        DestroyWindow(bmpBox);
        bmpBox = NULL;
    }
    if (dashGraphBox) {
        DestroyWindow(dashGraphBox);
        dashGraphBox = NULL;
    }
    if (badge3DBox) {
        DestroyWindow(badge3DBox);
        badge3DBox = NULL;
    }
    if (glanceBox) {
        DestroyWindow(glanceBox);
        glanceBox = NULL;
    }
}

static void clearPageControls(void) {
    for (int i = 0; i < 5; i++) {
        if (fields[i]) { DestroyWindow(fields[i]); fields[i] = NULL; }
        destroyIfExists(500 + i);
    }
    destroyIfExists(520);
    destroyIfExists(521);
    if (prefixCombo) { DestroyWindow(prefixCombo); prefixCombo = NULL; }
    if (timeHourCombo) { DestroyWindow(timeHourCombo); timeHourCombo = NULL; }
    if (timeMinCombo) { DestroyWindow(timeMinCombo); timeMinCombo = NULL; }
    if (timeAmPmCombo) { DestroyWindow(timeAmPmCombo); timeAmPmCombo = NULL; }
    if (availDayFromCombo) { DestroyWindow(availDayFromCombo); availDayFromCombo = NULL; }
    if (availDayToCombo) { DestroyWindow(availDayToCombo); availDayToCombo = NULL; }
    if (availTimeFromCombo) { DestroyWindow(availTimeFromCombo); availTimeFromCombo = NULL; }
    if (availTimeToCombo) { DestroyWindow(availTimeToCombo); availTimeToCombo = NULL; }
    if (listBox) { DestroyWindow(listBox); listBox = NULL; }
    if (searchBox) { DestroyWindow(searchBox); searchBox = NULL; }
    if (heading) { DestroyWindow(heading); heading = NULL; }
    if (infoLabel) { DestroyWindow(infoLabel); infoLabel = NULL; }
    sortBtn = NULL;

    cleanupDashboardVisuals();

    for (int id = 610; id <= 645; id++) destroyIfExists(id);
    for (int id = ID_SAVE; id <= ID_PROCESS; id++) destroyIfExists(id);

    if (mainWnd) {
        InvalidateRect(mainWnd, NULL, TRUE);
    }
}

static void addLabel(const char *s, int x, int y, int id) {
    makeControl("STATIC", s, 0, x, y, 130, 24, id);
}

static void showDashboard(void) {
    char b[256];
    clearPageControls();
    currentPage = 0;

    heading = makeControl("STATIC", "Hospital Command Dashboard", SS_LEFT, 275, 28, 510, 38, 610);
    if (heading && hBold) SendMessageA(heading, WM_SETFONT, (WPARAM)hBold, TRUE);

    badge3DBox = CreateWindowExA(
        0, "Medicare3DBadgeClass", "", WS_CHILD | WS_VISIBLE,
        825, 32, 215, 34, mainWnd, (HMENU)(INT_PTR)ID_BADGE_3D, GetModuleHandle(NULL), NULL
    );

    snprintf(b, sizeof b, "Patients\n\n%d", countPatients());
    HWND c1 = makeControl("STATIC", b, SS_CENTER | WS_BORDER, 275, 95, 195, 96, 611);
    if (c1 && hStatLbl) SendMessageA(c1, WM_SETFONT, (WPARAM)hStatLbl, TRUE);

    snprintf(b, sizeof b, "Doctors\n\n%d", countDoctors());
    HWND c2 = makeControl("STATIC", b, SS_CENTER | WS_BORDER, 485, 95, 195, 96, 612);
    if (c2 && hStatLbl) SendMessageA(c2, WM_SETFONT, (WPARAM)hStatLbl, TRUE);

    snprintf(b, sizeof b, "Appointments\n\n%d", countAppointments());
    HWND c3 = makeControl("STATIC", b, SS_CENTER | WS_BORDER, 695, 95, 195, 96, 613);
    if (c3 && hStatLbl) SendMessageA(c3, WM_SETFONT, (WPARAM)hStatLbl, TRUE);

    snprintf(b, sizeof b, "Queue (N / E)\n\n%d / %d", countQueue(normalFront), countQueue(emergencyFront));
    HWND c4 = makeControl("STATIC", b, SS_CENTER | WS_BORDER, 905, 95, 135, 96, 614);
    if (c4 && hStatLbl) SendMessageA(c4, WM_SETFONT, (WPARAM)hStatLbl, TRUE);

    if (currentPage == 0 && hLogoBmp) {
        bmpBox = makeControl("STATIC", "", SS_BITMAP | WS_BORDER, 275, 220, 360, 210, 626);
        if (bmpBox) SendMessageA(bmpBox, STM_SETIMAGE, IMAGE_BITMAP, (LPARAM)hLogoBmp);
    }

    dashGraphBox = CreateWindowExA(
        0, "MedicareDashGraphClass", "", WS_CHILD | WS_VISIBLE,
        (hLogoBmp ? 655 : 275), 220, (hLogoBmp ? 385 : 375), 225,
        mainWnd, (HMENU)(INT_PTR)ID_DASH_GRAPH, GetModuleHandle(NULL), NULL
    );

    int panelX = hLogoBmp ? 275 : 670;
    int panelW = hLogoBmp ? 765 : 370;
    int panelY = hLogoBmp ? 460 : 220;
    int panelH = hLogoBmp ? 165 : 225;

    glanceBox = CreateWindowExA(
        0, "MedicareGlanceClass", "", WS_CHILD | WS_VISIBLE,
        panelX, panelY, panelW, panelH,
        mainWnd, (HMENU)(INT_PTR)ID_GLANCE_PANEL, GetModuleHandle(NULL), NULL
    );
}

static void buildPage(int page) {
    const char *labels[5] = {0};
    const char *title = "";
    clearPageControls();
    currentPage = page;

    if (page == 1) {
        title = "Patient Management";
        labels[0] = "Name"; labels[1] = "Age"; labels[2] = "Gender"; labels[3] = "Phone";
        fieldCount = 4;
    } else if (page == 2) {
        title = "Doctor Management";
        labels[0] = "Name"; labels[1] = "Specialty"; labels[2] = "Availability";
        fieldCount = 3;
    } else if (page == 3) {
        title = "Appointment Management";
        labels[0] = "Patient ID"; labels[1] = "Doctor ID"; labels[2] = "Date (YYYY-MM-DD)"; labels[3] = "Time (H/M/AM-PM)";
        fieldCount = 4;
    } else {
        title = "Queue Management";
        fieldCount = 0;
    }

    heading = makeControl("STATIC", title, SS_LEFT, 275, 22, 700, 34, 610);
    if (heading && hBold) SendMessageA(heading, WM_SETFONT, (WPARAM)hBold, TRUE);

    for (int i = 0; i < fieldCount; i++) {
        addLabel(labels[i], 275, 70 + i * 42, 500 + i);

        if (page == 1 && i == 0) {
            prefixCombo = makeControl("COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL, 410, 68, 72, 120, ID_PREFIX_COMBO);
            SendMessageA(prefixCombo, CB_ADDSTRING, 0, (LPARAM)"None");
            SendMessageA(prefixCombo, CB_ADDSTRING, 0, (LPARAM)"Mr.");
            SendMessageA(prefixCombo, CB_ADDSTRING, 0, (LPARAM)"Mrs.");
            SendMessageA(prefixCombo, CB_ADDSTRING, 0, (LPARAM)"Ms.");
            SendMessageA(prefixCombo, CB_SETCURSEL, 0, 0);

            fields[i] = makeControl("EDIT", "", WS_BORDER | ES_AUTOHSCROLL, 488, 68, 142, 26, ID_F1 + i);
        } else if (page == 1 && i == 2) {
            fields[i] = makeControl("COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL, 410, 68 + i * 42, 220, 120, ID_F1 + i);
            SendMessageA(fields[i], CB_ADDSTRING, 0, (LPARAM)"Male");
            SendMessageA(fields[i], CB_ADDSTRING, 0, (LPARAM)"Female");
            SendMessageA(fields[i], CB_ADDSTRING, 0, (LPARAM)"Others");
            SendMessageA(fields[i], CB_SETCURSEL, 0, 0);
        } else if (page == 2 && i == 2) {
            initDoctorAvailabilityPicker(mainWnd);
            fields[i] = NULL;
        } else if (page == 3 && i == 2) {
            fields[i] = makeControl("EDIT", "", WS_BORDER | ES_AUTOHSCROLL, 410, 68 + i * 42, 220, 26, ID_F1 + i);
            SendMessageA(fields[i], EM_LIMITTEXT, 10, 0);
        } else if (page == 3 && i == 3) {
            initAppointmentTimePicker(mainWnd);
            fields[i] = NULL;
        } else {
            fields[i] = makeControl("EDIT", "", WS_BORDER | ES_AUTOHSCROLL, 410, 68 + i * 42, 220, 26, ID_F1 + i);
        }
    }

    if (page != 4) {
        makeControl("BUTTON", "Add Record", BS_PUSHBUTTON, 650, 70, 125, 32, ID_SAVE);
        makeControl("BUTTON", "Update Selected", BS_PUSHBUTTON, 785, 70, 145, 32, ID_UPDATE);
        makeControl("BUTTON", "Delete Selected", BS_PUSHBUTTON, 940, 70, 135, 32, ID_DELETE);
        makeControl("BUTTON", "Clear Form", BS_PUSHBUTTON, 650, 112, 125, 32, ID_CLEAR);

        searchBox = makeControl("EDIT", "", WS_BORDER | ES_AUTOHSCROLL, 275, 260, 260, 28, ID_SEARCH_EDIT);
        makeControl("BUTTON", "Search", BS_PUSHBUTTON, 545, 258, 90, 32, ID_SEARCH_BTN);

        sortBtn = makeControl("BUTTON", "Sort: Normal", BS_PUSHBUTTON, 645, 258, 135, 32, ID_SORT_BTN);
        updateSortButtonLabel();

        makeControl("STATIC", "Click a row below to load it into the form before clicking Update Selected or Delete Selected.", 0, 275, 305, 800, 32, 620);
    } else {
        makeControl("STATIC", "Patient ID", 0, 275, 75, 100, 24, 621);
        fields[0] = makeControl("EDIT", "", WS_BORDER | ES_AUTOHSCROLL, 380, 72, 180, 27, ID_F1);
        makeControl("BUTTON", "Add Normal", BS_PUSHBUTTON, 580, 70, 120, 32, ID_ADD_NORMAL);
        makeControl("BUTTON", "Add Emergency", BS_PUSHBUTTON, 710, 70, 140, 32, ID_ADD_EMERGENCY);
        makeControl("BUTTON", "Process Next", BS_PUSHBUTTON, 860, 70, 130, 32, ID_PROCESS);
        makeControl("STATIC", "Emergency patients are processed first; normal patients follow FIFO order.", 0, 275, 115, 700, 28, 622);
    }

    listBox = makeControl("LISTBOX", "", WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 275, 355, 800, 300, ID_LIST);
    infoLabel = makeControl("STATIC", "", 0, 275, 665, 800, 25, 623);
    refreshList();
}

static int selectedId(void) {
    char b[500];
    int sel = (int)SendMessageA(listBox, LB_GETCURSEL, 0, 0);
    if (sel == LB_ERR) return 0;
    SendMessageA(listBox, LB_GETTEXT, sel, (LPARAM)b);
    char *p = strstr(b, "ID:");
    if (!p) return 0;
    return atoi(p + 3);
}

static void loadSelected(void) {
    int id = selectedId();
    char b[32];
    if (!id) { setInfo("Select a record first."); return; }

    prevDateLen = 0;

    if (currentPage == 1) {
        Patient *p = findPatient(id);
        if (p) {
            if (prefixCombo) SendMessageA(prefixCombo, CB_SETCURSEL, 0, 0);
            SetWindowTextA(fields[0], p->name);
            snprintf(b, sizeof b, "%d", p->age);
            SetWindowTextA(fields[1], b);
            selectComboValue(fields[2], p->gender);
            SetWindowTextA(fields[3], p->phone);
        }
    } else if (currentPage == 2) {
        Doctor *d = findDoctor(id);
        if (d) {
            SetWindowTextA(fields[0], d->name);
            SetWindowTextA(fields[1], d->specialty);
            setDoctorAvailabilityFromString(d->availability);
        }
    } else if (currentPage == 3) {
        Appointment *a = NULL;
        for (Appointment *cur = appointments; cur; cur = cur->next) {
            if (cur->id == id) { a = cur; break; }
        }
        if (a) {
            snprintf(b, sizeof b, "%d", a->patientId); SetWindowTextA(fields[0], b);
            snprintf(b, sizeof b, "%d", a->doctorId);  SetWindowTextA(fields[1], b);
            SetWindowTextA(fields[2], a->date);
            prevDateLen = (int)strlen(a->date);
            setAppointmentTimePickerFromString(a->time);
        }
    }
    setInfo("Record loaded into the form.");
}

static void addRecord(void) {
    char a[MAX_TEXT], b[MAX_TEXT], c[MAX_TEXT], d[MAX_TEXT];
    getText(fields[0], a, sizeof a);
    if (!a[0]) { setInfo("First field is required."); return; }

    if (currentPage == 1) {
        char prefix[32] = "None", finalName[MAX_TEXT];
        if (prefixCombo) getText(prefixCombo, prefix, sizeof prefix);
        applyPrefixIfMissing(finalName, sizeof finalName, a, prefix);

        getText(fields[1], b, sizeof b);
        getText(fields[2], c, sizeof c);
        getText(fields[3], d, sizeof d);
        int n = atoi(b);
        if (n < 0 || n > 120 || !c[0] || !d[0]) {
            setInfo("Enter a valid age (0-120), gender, and phone.");
            return;
        }
        Patient *p = calloc(1, sizeof *p);
        if (!p) { setInfo("Memory allocation failed."); return; }
        p->id = nextPatientId();
        copyText(p->name, finalName, sizeof p->name);
        p->age = n;
        copyText(p->gender, c, sizeof p->gender);
        copyText(p->phone, d, sizeof p->phone);
        p->next = patients;
        patients = p;
    } else if (currentPage == 2) {
        char docName[MAX_TEXT];
        applyPrefixIfMissing(docName, sizeof docName, a, "Dr.");

        getText(fields[1], b, sizeof b);
        getFormattedDoctorAvailability(c, sizeof c);
        if (!b[0] || !c[0]) { setInfo("Specialty and availability are required."); return; }
        Doctor *doc = calloc(1, sizeof *doc);
        if (!doc) { setInfo("Memory allocation failed."); return; }
        doc->id = nextDoctorId();
        copyText(doc->name, docName, sizeof doc->name);
        copyText(doc->specialty, b, sizeof doc->specialty);
        copyText(doc->availability, c, sizeof doc->availability);
        doc->next = doctors;
        doctors = doc;
    } else if (currentPage == 3) {
        getText(fields[1], b, sizeof b);
        getText(fields[2], c, sizeof c);
        getFormattedTimePicker(d, sizeof d);
        int pid = atoi(a), did = atoi(b);
        if (!findPatient(pid) || !findDoctor(did) || !isValidStrictDate(c) || !d[0]) {
            setInfo("Enter valid IDs, strict date YYYY-MM-DD (Month 01-12), and time.");
            return;
        }
        int conflict = hasAppointmentConflict(pid, did, c, d, 0);
        if (conflict != 0) {
            const char *msg =
                (conflict == 3) ? "Scheduling conflict: Both the selected patient and doctor already have an appointment on this date and time." :
                (conflict == 1) ? "Doctor unavailable: The selected doctor already has an appointment scheduled on this date and time." :
                                  "Patient conflict: This patient already has another appointment scheduled on this date and time.";
            MessageBoxA(mainWnd, msg, "Appointment Conflict", MB_OK | MB_ICONWARNING);
            setInfo(msg);
            return;
        }
        Appointment *appt = calloc(1, sizeof *appt);
        if (!appt) { setInfo("Memory allocation failed."); return; }
        appt->id = nextAppointmentId();
        appt->patientId = pid;
        appt->doctorId = did;
        copyText(appt->date, c, sizeof appt->date);
        copyText(appt->time, d, sizeof appt->time);
        copyText(appt->status, "Booked", sizeof appt->status);
        appt->next = appointments;
        appointments = appt;
    }

    saveData();
    refreshList();
    setInfo("Record added successfully.");
    clearFields();
}

static void updateRecord(void) {
    int id = selectedId();
    char a[MAX_TEXT], b[MAX_TEXT], c[MAX_TEXT], d[MAX_TEXT];
    if (!id) { setInfo("Select a record to update."); return; }

    getText(fields[0], a, sizeof a);
    getText(fields[1], b, sizeof b);
    if (currentPage == 2) {
        getFormattedDoctorAvailability(c, sizeof c);
    } else {
        getText(fields[2], c, sizeof c);
    }

    if (currentPage == 1) {
        Patient *p = findPatient(id);
        if (!p) { setInfo("Patient record not found."); return; }

        char prefix[32] = "None", finalName[MAX_TEXT];
        if (prefixCombo) getText(prefixCombo, prefix, sizeof prefix);
        applyPrefixIfMissing(finalName, sizeof finalName, a, prefix);

        getText(fields[3], d, sizeof d);
        int n = atoi(b);
        if (!finalName[0] || n < 0 || n > 120 || !c[0] || !d[0]) {
            setInfo("Enter a valid name, age (0-120), gender, and phone.");
            return;
        }
        copyText(p->name, finalName, sizeof p->name);
        p->age = n;
        copyText(p->gender, c, sizeof p->gender);
        copyText(p->phone, d, sizeof p->phone);
    } else if (currentPage == 2) {
        Doctor *doc = findDoctor(id);
        if (!doc) { setInfo("Doctor record not found."); return; }

        char docName[MAX_TEXT];
        applyPrefixIfMissing(docName, sizeof docName, a, "Dr.");
        if (!docName[0] || !b[0] || !c[0]) {
            setInfo("Name, specialty, and availability are required.");
            return;
        }
        copyText(doc->name, docName, sizeof doc->name);
        copyText(doc->specialty, b, sizeof doc->specialty);
        copyText(doc->availability, c, sizeof doc->availability);
    } else if (currentPage == 3) {
        Appointment *appt = NULL;
        for (Appointment *cur = appointments; cur; cur = cur->next) {
            if (cur->id == id) { appt = cur; break; }
        }
        if (!appt) { setInfo("Appointment record not found."); return; }

        getFormattedTimePicker(d, sizeof d);
        int pid = atoi(a), did = atoi(b);
        if (!findPatient(pid) || !findDoctor(did) || !isValidStrictDate(c) || !d[0]) {
            setInfo("Enter valid IDs, strict date YYYY-MM-DD (Month 01-12), and time.");
            return;
        }
        int conflict = hasAppointmentConflict(pid, did, c, d, appt->id);
        if (conflict != 0) {
            const char *msg =
                (conflict == 3) ? "Scheduling conflict: Both the selected patient and doctor already have an appointment on this date and time." :
                (conflict == 1) ? "Doctor unavailable: The selected doctor already has an appointment scheduled on this date and time." :
                                  "Patient conflict: This patient already has another appointment scheduled on this date and time.";
            MessageBoxA(mainWnd, msg, "Appointment Conflict", MB_OK | MB_ICONWARNING);
            setInfo(msg);
            return;
        }
        appt->patientId = pid;
        appt->doctorId = did;
        copyText(appt->date, c, sizeof appt->date);
        copyText(appt->time, d, sizeof appt->time);
    }

    saveData();
    refreshList();
    setInfo("Record updated successfully.");
    clearFields();
}

static void deleteRecord(void) {
    int id = selectedId();
    if (!id) { setInfo("Select a record to delete."); return; }

    if (currentPage == 1) {
        Patient **pp = &patients;
        while (*pp) {
            if ((*pp)->id == id) {
                Patient *t = *pp;
                *pp = t->next;
                free(t);
                saveData();
                refreshList();
                setInfo("Patient deleted.");
                clearFields();
                return;
            }
            pp = &(*pp)->next;
        }
    } else if (currentPage == 2) {
        Doctor **dd = &doctors;
        while (*dd) {
            if ((*dd)->id == id) {
                Doctor *t = *dd;
                *dd = t->next;
                free(t);
                saveData();
                refreshList();
                setInfo("Doctor deleted.");
                clearFields();
                return;
            }
            dd = &(*dd)->next;
        }
    } else if (currentPage == 3) {
        Appointment **aa = &appointments;
        while (*aa) {
            if ((*aa)->id == id) {
                Appointment *t = *aa;
                *aa = t->next;
                free(t);
                saveData();
                refreshList();
                setInfo("Appointment deleted.");
                clearFields();
                return;
            }
            aa = &(*aa)->next;
        }
    }
    setInfo("Record not found.");
}

static int containsSubstrInsensitive(const char *haystack, const char *needleLower) {
    char hLower[512];
    if (!needleLower[0]) return 1;
    toLowerCopy(hLower, haystack ? haystack : "", sizeof hLower);
    return strstr(hLower, needleLower) != NULL;
}

static void runSearch(void) {
    char query[MAX_TEXT], queryLower[MAX_TEXT], line[500];
    if (!searchBox || !listBox) return;

    getText(searchBox, query, sizeof query);
    if (!query[0]) {
        refreshList();
        setInfo("Showing all records.");
        return;
    }

    applyListOrder();
    toLowerCopy(queryLower, query, sizeof queryLower);
    SendMessageA(listBox, LB_RESETCONTENT, 0, 0);

    int matches = 0;
    if (currentPage == 1) {
        for (Patient *p = patients; p; p = p->next) {
            snprintf(line, sizeof line, "ID:%d | %s | Age:%d | %s | %s", p->id, p->name, p->age, p->gender, p->phone);
            if (containsSubstrInsensitive(line, queryLower)) {
                addListLine(line);
                matches++;
            }
        }
    } else if (currentPage == 2) {
        for (Doctor *d = doctors; d; d = d->next) {
            snprintf(line, sizeof line, "ID:%d | %s | %s | %s", d->id, d->name, d->specialty, d->availability);
            if (containsSubstrInsensitive(line, queryLower)) {
                addListLine(line);
                matches++;
            }
        }
    } else if (currentPage == 3) {
        for (Appointment *a = appointments; a; a = a->next) {
            snprintf(line, sizeof line, "ID:%d | Patient:%d | Doctor:%d | %s %s | %s",
                     a->id, a->patientId, a->doctorId, a->date, a->time, a->status);
            if (containsSubstrInsensitive(line, queryLower)) {
                addListLine(line);
                matches++;
            }
        }
    }

    snprintf(line, sizeof line, "Found %d matching record(s).", matches);
    setInfo(line);
}

static int isPatientInQueueList(QueueNode *q, int pid) {
    for (; q; q = q->next) {
        if (q->patientId == pid) return 1;
    }
    return 0;
}

static int isPatientInAnyQueue(int pid) {
    return isPatientInQueueList(emergencyFront, pid) || isPatientInQueueList(normalFront, pid);
}

static void enqueuePatient(int emergency) {
    char buf[64];
    getText(fields[0], buf, sizeof buf);
    int pid = atoi(buf);
    if (pid <= 0 || !findPatient(pid)) {
        setInfo("Enter a valid existing Patient ID.");
        return;
    }

    if (isPatientInAnyQueue(pid)) {
        setInfo("Patient already exist in queue.");
        return;
    }

    QueueNode *node = calloc(1, sizeof *node);
    if (!node) { setInfo("Memory allocation failed."); return; }
    node->patientId = pid;
    node->priority = emergency ? 1 : 0;

    if (emergency) {
        if (!emergencyFront) {
            emergencyFront = node;
        } else {
            QueueNode *cur = emergencyFront;
            while (cur->next) cur = cur->next;
            cur->next = node;
        }
        setInfo("Patient added to EMERGENCY queue.");
    } else {
        if (normalRear) normalRear->next = node;
        else normalFront = node;
        normalRear = node;
        setInfo("Patient added to NORMAL queue.");
    }

    saveData();
    refreshList();
    SetWindowTextA(fields[0], "");
}

static void processNextPatient(void) {
    QueueNode *node = NULL;
    const char *kind = "";

    if (emergencyFront) {
        node = emergencyFront;
        emergencyFront = node->next;
        kind = "EMERGENCY";
    } else if (normalFront) {
        node = normalFront;
        normalFront = node->next;
        if (!normalFront) normalRear = NULL;
        kind = "NORMAL";
    } else {
        setInfo("Both queues are empty.");
        return;
    }

    Patient *p = findPatient(node->patientId);
    char msg[256];
    snprintf(msg, sizeof msg, "Processed [%s] Patient ID:%d (%s).",
             kind, node->patientId, p ? p->name : "Unknown");
    free(node);

    saveData();
    refreshList();
    setInfo(msg);
}

static void formatDateInput(HWND edit) {
    char buf[32];
    if (!edit) return;
    GetWindowTextA(edit, buf, sizeof buf);
    int len = (int)strlen(buf);
    if (len > prevDateLen && (len == 4 || len == 7)) {
        char formatted[32];
        snprintf(formatted, sizeof formatted, "%s-", buf);
        SetWindowTextA(edit, formatted);
        SendMessageA(edit, EM_SETSEL, (WPARAM)strlen(formatted), (LPARAM)strlen(formatted));
        len = (int)strlen(formatted);
    }
    prevDateLen = len;
}

static void createSidebar(void) {
    makeControl("STATIC", "MEDICARE", SS_LEFT, 24, 28, 210, 32, 601);
    HWND brand = GetDlgItem(mainWnd, 601);
    if (brand && hBrand) SendMessageA(brand, WM_SETFONT, (WPARAM)hBrand, TRUE);

    makeControl("BUTTON", "Dashboard", BS_PUSHBUTTON, 24, 85, 200, 38, ID_NAV_DASH);
    makeControl("BUTTON", "Patients", BS_PUSHBUTTON, 24, 133, 200, 38, ID_NAV_PAT);
    makeControl("BUTTON", "Doctors", BS_PUSHBUTTON, 24, 181, 200, 38, ID_NAV_DOC);
    makeControl("BUTTON", "Appointments", BS_PUSHBUTTON, 24, 229, 200, 38, ID_NAV_APPT);
    makeControl("BUTTON", "Queue", BS_PUSHBUTTON, 24, 277, 200, 38, ID_NAV_QUEUE);
}

static void initResources(void) {
    hFont = CreateFontA(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
    hBold = CreateFontA(-22, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
    hBrand = CreateFontA(-20, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                         CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
    hStatLbl = CreateFontA(-16, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                         CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
    hBadge3D = CreateFontA(-13, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                          CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");

    brBg = CreateSolidBrush(RGB(244, 247, 251));
    brSidebar = CreateSolidBrush(RGB(27, 46, 74));
    brWhite = CreateSolidBrush(RGB(255, 255, 255));
    hLogoBmp = (HBITMAP)LoadImageA(NULL, "hospital_banner.bmp", IMAGE_BITMAP, 360, 210, LR_LOADFROMFILE);
}

static void cleanupResources(void) {
    cleanupDashboardVisuals();
    if (hLogoBmp) { DeleteObject(hLogoBmp); hLogoBmp = NULL; }
    if (hFont) { DeleteObject(hFont); hFont = NULL; }
    if (hBold) { DeleteObject(hBold); hBold = NULL; }
    if (hBrand) { DeleteObject(hBrand); hBrand = NULL; }
    if (hStatLbl) { DeleteObject(hStatLbl); hStatLbl = NULL; }
    if (hBadge3D) { DeleteObject(hBadge3D); hBadge3D = NULL; }
    if (brBg) { DeleteObject(brBg); brBg = NULL; }
    if (brSidebar) { DeleteObject(brSidebar); brSidebar = NULL; }
    if (brWhite) { DeleteObject(brWhite); brWhite = NULL; }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE:
            mainWnd = hwnd;
            registerVisualClasses();
            initResources();
            createSidebar();
            showDashboard();
            SetTimer(hwnd, TIMER_PULSE, 1200, NULL);
            return 0;

        case WM_TIMER:
            if (wParam == TIMER_PULSE && currentPage == 0) {
                pulsePhase = !pulsePhase;
                if (dashGraphBox) InvalidateRect(dashGraphBox, NULL, TRUE);
                if (badge3DBox) InvalidateRect(badge3DBox, NULL, TRUE);
                if (glanceBox) InvalidateRect(glanceBox, NULL, TRUE);
            }
            return 0;

        case WM_ERASEBKGND: {
            HDC hdc = (HDC)wParam;
            RECT rc, side;
            GetClientRect(hwnd, &rc);
            side = rc;
            side.right = 248;
            FillRect(hdc, &rc, brBg);
            FillRect(hdc, &side, brSidebar);
            return 1;
        }

        case WM_CTLCOLORSTATIC: {
            HDC hdc = (HDC)wParam;
            HWND ctrl = (HWND)lParam;
            int id = GetDlgCtrlID(ctrl);
            if (id == 601) {
                SetTextColor(hdc, RGB(255, 255, 255));
                SetBkColor(hdc, RGB(27, 46, 74));
                return (LRESULT)brSidebar;
            }
            SetTextColor(hdc, RGB(24, 34, 48));
            SetBkColor(hdc, (id >= 611 && id <= 616) ? RGB(255, 255, 255) : RGB(244, 247, 251));
            return (LRESULT)((id >= 611 && id <= 616) ? brWhite : brBg);
        }

        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);

            if (code == EN_CHANGE && currentPage == 3 && (HWND)lParam == fields[2]) {
                formatDateInput(fields[2]);
                return 0;
            }
            if (code == LBN_SELCHANGE && id == ID_LIST && currentPage >= 1 && currentPage <= 3) {
                loadSelected();
                return 0;
            }

            switch (id) {
                case ID_NAV_DASH:  showDashboard(); break;
                case ID_NAV_PAT:   buildPage(1); break;
                case ID_NAV_DOC:   buildPage(2); break;
                case ID_NAV_APPT:  buildPage(3); break;
                case ID_NAV_QUEUE: buildPage(4); break;
                case ID_SAVE:          addRecord(); break;
                case ID_UPDATE:        updateRecord(); break;
                case ID_DELETE:        deleteRecord(); break;
                case ID_CLEAR:         clearFields(); break;
                case ID_SEARCH_BTN:    runSearch(); break;
                case ID_SORT_BTN:      toggleSort(); break;
                case ID_ADD_NORMAL:    enqueuePatient(0); break;
                case ID_ADD_EMERGENCY: enqueuePatient(1); break;
                case ID_PROCESS:       processNextPatient(); break;
            }
            return 0;
        }

        case WM_DESTROY:
            KillTimer(hwnd, TIMER_PULSE);
            saveData();
            freePatients();
            freeDoctors();
            freeAppointments();
            freeQueues();
            cleanupResources();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    (void)hPrev; (void)lpCmd;

    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    loadData();

    WNDCLASSEXA wc = {0};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.lpszClassName = "MedicareWin32Class";

    if (!RegisterClassExA(&wc)) return 1;

    HWND hwnd = CreateWindowExA(
        0, "MedicareWin32Class", APP_TITLE,
        WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX & ~WS_THICKFRAME,
        CW_USEDEFAULT, CW_USEDEFAULT, 1110, 745,
        NULL, NULL, hInst, NULL
    );
    if (!hwnd) return 1;

    ShowWindow(hwnd, nShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return (int)msg.wParam;
}