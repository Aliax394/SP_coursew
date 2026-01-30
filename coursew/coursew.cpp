#define WIN32_LEAN_AND_MEAN
#define _WIN32_IE 0x0500   // нужно для ListView_SortItemsEx

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <tlhelp32.h>

#define PSAPI_VERSION 1
#include <psapi.h>

#include <tchar.h>
#include <stdlib.h>

#pragma comment(lib, "Comctl32.lib")
#pragma comment(lib, "Psapi.lib")

#ifndef ARRAYSIZE
#define ARRAYSIZE(a) (sizeof(a)/sizeof((a)[0]))
#endif

// Идентификаторы контролов
#define IDC_PROCESS_LIST   1001
#define ID_BTN_REFRESH     1002
#define ID_BTN_KILL        1003
#define ID_BTN_THREADS     1004

// Идентификаторы пунктов контекстного меню приоритета
#define ID_PRIORITY_REALTIME     2001
#define ID_PRIORITY_HIGH         2002
#define ID_PRIORITY_ABOVENORMAL  2003
#define ID_PRIORITY_NORMAL       2004
#define ID_PRIORITY_BELOWNORMAL  2005
#define ID_PRIORITY_IDLE         2006

HWND g_hMainWnd = NULL;
HWND g_hListView = NULL;
HWND g_hBtnRefresh = NULL;
HWND g_hBtnKill = NULL;
HWND g_hBtnThreads = NULL;

// Информация для сортировки ListView
struct SORT_INFO
{
    int  column;
    BOOL ascending;
};

SORT_INFO g_SortInfo = { 0, TRUE };

// Прототипы
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam);
void   CreateChildControls(HWND hWnd);
void   InitListViewColumns(HWND hListView);
void   RefreshProcessList();
BOOL   GetProcessMemoryKB(DWORD pid, DWORD* pMemKB);
BOOL   GetProcessPriorityClassName(DWORD pid, LPTSTR buffer, size_t cchBuffer);
BOOL   SetProcessPriorityClassByPid(DWORD pid, DWORD priorityClass);

BOOL   GetSelectedProcess(DWORD* pPid, LPTSTR name, size_t cchName);
void   KillSelectedProcess(HWND hWndParent);

void   ShowThreadsForSelectedProcess(HWND hWndParent);
BOOL   BuildThreadListString(DWORD pid, LPTSTR buffer, size_t cchBuffer);

void   OnListViewColumnClick(int iSubItem);
int    CALLBACK ListViewCompareProc(LPARAM lParam1, LPARAM lParam2, LPARAM lParamSort);

void   ShowListViewContextMenu(HWND hWndParent, int x, int y);
void   ChangePriorityForSelectedProcess(HWND hWndParent, DWORD priorityClass);

// ---------------------------------------------------------------------------
// WinMain — точка входа
// ---------------------------------------------------------------------------
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
    LPSTR lpCmdLine, int nCmdShow)
{
    // Инициализация общих контролов (ListView)
    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_LISTVIEW_CLASSES;
    InitCommonControlsEx(&icc);

    const TCHAR CLASS_NAME[] = _T("SimpleTaskManagerWindowClass");

    WNDCLASSEX wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.cbClsExtra = 0;
    wc.cbWndExtra = 0;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszMenuName = NULL;
    wc.lpszClassName = CLASS_NAME;
    wc.hIconSm = wc.hIcon;

    if (!RegisterClassEx(&wc))
    {
        MessageBox(NULL, _T("Не удалось зарегистрировать класс окна."),
            _T("Ошибка"), MB_ICONERROR);
        return 0;
    }

    HWND hWnd = CreateWindowEx(
        0,
        CLASS_NAME,
        _T("Простой диспетчер задач (WinAPI)"),
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT,
        900, 600,
        NULL,
        NULL,
        hInstance,
        NULL
    );

    if (!hWnd)
    {
        MessageBox(NULL, _T("Не удалось создать главное окно."),
            _T("Ошибка"), MB_ICONERROR);
        return 0;
    }

    ShowWindow(hWnd, nCmdShow);
    UpdateWindow(hWnd);

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    return (int)msg.wParam;
}

// ---------------------------------------------------------------------------
// Создание дочерних контролов: ListView + кнопки
// ---------------------------------------------------------------------------
void CreateChildControls(HWND hWnd)
{
    g_hMainWnd = hWnd;

    RECT rc;
    GetClientRect(hWnd, &rc);

    const int padding = 8;
    const int buttonHeight = 26;
    const int buttonWidth = 120;

    int width = rc.right - rc.left;
    int height = rc.bottom - rc.top;
    int listHeight = height - buttonHeight - 3 * padding;
    if (listHeight < 50)
        listHeight = 50;

    // ListView
    g_hListView = CreateWindowEx(
        WS_EX_CLIENTEDGE,
        WC_LISTVIEW,
        NULL,
        WS_CHILD | WS_VISIBLE | LVS_REPORT |
        LVS_SINGLESEL | LVS_SHOWSELALWAYS,
        padding,
        padding,
        width - 2 * padding,
        listHeight,
        hWnd,
        (HMENU)IDC_PROCESS_LIST,
        GetModuleHandle(NULL),
        NULL
    );

    if (!g_hListView)
        return;

    // Расширенные стили ListView
    ListView_SetExtendedListViewStyle(
        g_hListView,
        LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES
    );

    InitListViewColumns(g_hListView);

    // Кнопка "Обновить"
    int yButtons = padding + listHeight + padding;

    g_hBtnRefresh = CreateWindowEx(
        0,
        _T("BUTTON"),
        _T("Обновить"),
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        padding,
        yButtons,
        buttonWidth,
        buttonHeight,
        hWnd,
        (HMENU)ID_BTN_REFRESH,
        GetModuleHandle(NULL),
        NULL
    );

    // Кнопка "Завершить процесс"
    g_hBtnKill = CreateWindowEx(
        0,
        _T("BUTTON"),
        _T("Завершить процесс"),
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        padding + buttonWidth + padding,
        yButtons,
        160,
        buttonHeight,
        hWnd,
        (HMENU)ID_BTN_KILL,
        GetModuleHandle(NULL),
        NULL
    );

    // Кнопка "Потоки..."
    g_hBtnThreads = CreateWindowEx(
        0,
        _T("BUTTON"),
        _T("Потоки..."),
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        padding + buttonWidth + padding + 160 + padding,
        yButtons,
        120,
        buttonHeight,
        hWnd,
        (HMENU)ID_BTN_THREADS,
        GetModuleHandle(NULL),
        NULL
    );
}

// ---------------------------------------------------------------------------
// Инициализация колонок ListView
// 0 - Имя процесса
// 1 - PID
// 2 - Потоки
// 3 - Приоритет
// 4 - Память (КБ)
// ---------------------------------------------------------------------------
void InitListViewColumns(HWND hListView)
{
    RECT rc;
    GetClientRect(hListView, &rc);
    int width = rc.right - rc.left;

    LVCOLUMN col;
    ZeroMemory(&col, sizeof(col));
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;

    static TCHAR colName0[] = _T("Имя процесса");
    static TCHAR colName1[] = _T("PID");
    static TCHAR colName2[] = _T("Потоки");
    static TCHAR colName3[] = _T("Приоритет");
    static TCHAR colName4[] = _T("Память (КБ)");

    // Имя процесса
    col.pszText = colName0;
    col.cx = width * 3 / 10;
    col.iSubItem = 0;
    ListView_InsertColumn(hListView, 0, &col);

    // PID
    col.pszText = colName1;
    col.cx = width * 1 / 10;
    col.iSubItem = 1;
    ListView_InsertColumn(hListView, 1, &col);

    // Потоки
    col.pszText = colName2;
    col.cx = width * 1 / 10;
    col.iSubItem = 2;
    ListView_InsertColumn(hListView, 2, &col);

    // Приоритет
    col.pszText = colName3;
    col.cx = width * 2 / 10;
    col.iSubItem = 3;
    ListView_InsertColumn(hListView, 3, &col);

    // Память
    col.pszText = colName4;
    col.cx = width * 3 / 10;
    col.iSubItem = 4;
    ListView_InsertColumn(hListView, 4, &col);
}

// ---------------------------------------------------------------------------
// Обновить список процессов
// ---------------------------------------------------------------------------
void RefreshProcessList()
{
    if (!g_hListView)
        return;

    ListView_DeleteAllItems(g_hListView);

    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnap == INVALID_HANDLE_VALUE)
    {
        MessageBox(g_hMainWnd, _T("Не удалось получить снимок процессов."),
            _T("Ошибка"), MB_ICONERROR);
        return;
    }

    PROCESSENTRY32 pe32;
    pe32.dwSize = sizeof(PROCESSENTRY32);

    if (!Process32First(hSnap, &pe32))
    {
        CloseHandle(hSnap);
        MessageBox(g_hMainWnd, _T("Process32First вернул ошибку."),
            _T("Ошибка"), MB_ICONERROR);
        return;
    }

    int index = 0;
    do
    {
        LVITEM item;
        ZeroMemory(&item, sizeof(item));
        item.mask = LVIF_TEXT | LVIF_PARAM;
        item.iItem = index;
        item.iSubItem = 0;
        item.pszText = pe32.szExeFile;       // имя процесса
        item.lParam = pe32.th32ProcessID;   // PID в lParam

        int row = ListView_InsertItem(g_hListView, &item);
        if (row >= 0)
        {
            TCHAR buf[64];

            // PID
            _stprintf_s(buf, _T("%u"), pe32.th32ProcessID);
            ListView_SetItemText(g_hListView, row, 1, buf);

            // Кол-во потоков (из PROCESSENTRY32)
            _stprintf_s(buf, _T("%u"), pe32.cntThreads);
            ListView_SetItemText(g_hListView, row, 2, buf);

            // Приоритет процесса (класс)
            if (GetProcessPriorityClassName(pe32.th32ProcessID, buf, ARRAYSIZE(buf)))
            {
                ListView_SetItemText(g_hListView, row, 3, buf);
            }
            else
            {
                _tcscpy_s(buf, _T("-"));
                ListView_SetItemText(g_hListView, row, 3, buf);
            }

            // Память (WorkingSet)
            DWORD memKB = 0;
            if (GetProcessMemoryKB(pe32.th32ProcessID, &memKB))
            {
                _stprintf_s(buf, _T("%u"), memKB);
                ListView_SetItemText(g_hListView, row, 4, buf);
            }
            else
            {
                _tcscpy_s(buf, _T("-"));
                ListView_SetItemText(g_hListView, row, 4, buf);
            }
        }

        ++index;
    } while (Process32Next(hSnap, &pe32));

    CloseHandle(hSnap);
}

// ---------------------------------------------------------------------------
// Получить использование памяти процесса (WorkingSet) в килобайтах
// ---------------------------------------------------------------------------
BOOL GetProcessMemoryKB(DWORD pid, DWORD* pMemKB)
{
    if (!pMemKB)
        return FALSE;

    HANDLE hProc = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ,
        FALSE, pid);
    if (!hProc)
    {
        return FALSE;
    }

    PROCESS_MEMORY_COUNTERS pmc;
    if (!GetProcessMemoryInfo(hProc, &pmc, sizeof(pmc)))
    {
        CloseHandle(hProc);
        return FALSE;
    }

    CloseHandle(hProc);

    *pMemKB = (DWORD)(pmc.WorkingSetSize / 1024);
    return TRUE;
}

// ---------------------------------------------------------------------------
// Получить строковое имя класса приоритета процесса по PID
// ---------------------------------------------------------------------------
BOOL GetProcessPriorityClassName(DWORD pid, LPTSTR buffer, size_t cchBuffer)
{
    if (!buffer || cchBuffer == 0)
        return FALSE;

    HANDLE hProc = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!hProc)
        return FALSE;

    DWORD prio = GetPriorityClass(hProc);
    CloseHandle(hProc);

    if (!prio)
        return FALSE;

    LPCTSTR name = _T("Неизвестно");

    switch (prio)
    {
    case REALTIME_PRIORITY_CLASS:
        name = _T("Realtime");
        break;
    case HIGH_PRIORITY_CLASS:
        name = _T("High");
        break;
    case ABOVE_NORMAL_PRIORITY_CLASS:
        name = _T("AboveNormal");
        break;
    case NORMAL_PRIORITY_CLASS:
        name = _T("Normal");
        break;
    case BELOW_NORMAL_PRIORITY_CLASS:
        name = _T("BelowNormal");
        break;
    case IDLE_PRIORITY_CLASS:
        name = _T("Idle");
        break;
    default:
        name = _T("Неизвестно");
        break;
    }

    _tcsncpy_s(buffer, cchBuffer, name, _TRUNCATE);
    return TRUE;
}

// ---------------------------------------------------------------------------
// Установить класс приоритета процесса по PID
// ---------------------------------------------------------------------------
BOOL SetProcessPriorityClassByPid(DWORD pid, DWORD priorityClass)
{
    HANDLE hProc = OpenProcess(PROCESS_SET_INFORMATION, FALSE, pid);
    if (!hProc)
        return FALSE;

    BOOL ok = SetPriorityClass(hProc, priorityClass);
    CloseHandle(hProc);
    return ok;
}

// ---------------------------------------------------------------------------
// Получить выбранный процесс (PID + имя)
// ---------------------------------------------------------------------------
BOOL GetSelectedProcess(DWORD* pPid, LPTSTR name, size_t cchName)
{
    if (!g_hListView)
        return FALSE;

    int sel = ListView_GetNextItem(g_hListView, -1, LVNI_SELECTED);
    if (sel == -1)
        return FALSE;

    if (name && cchName > 0)
    {
        ListView_GetItemText(g_hListView, sel, 0, name, (int)cchName);
    }

    LVITEM item;
    ZeroMemory(&item, sizeof(item));
    item.mask = LVIF_PARAM;
    item.iItem = sel;

    if (!ListView_GetItem(g_hListView, &item))
        return FALSE;

    if (pPid)
        *pPid = (DWORD)item.lParam;

    return TRUE;
}

// ---------------------------------------------------------------------------
// Завершить выбранный процесс
// ---------------------------------------------------------------------------
void KillSelectedProcess(HWND hWndParent)
{
    DWORD pid;
    TCHAR name[260];

    if (!GetSelectedProcess(&pid, name, ARRAYSIZE(name)))
    {
        MessageBox(hWndParent, _T("Сначала выберите процесс."),
            _T("Информация"), MB_ICONINFORMATION);
        return;
    }

    TCHAR msg[512];
    _stprintf_s(msg, _T("Завершить процесс \"%s\" (PID = %u)?"),
        name, pid);

    if (MessageBox(hWndParent, msg,
        _T("Подтверждение"),
        MB_ICONWARNING | MB_YESNO) != IDYES)
    {
        return;
    }

    HANDLE hProc = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (!hProc)
    {
        MessageBox(hWndParent,
            _T("Не удалось открыть процесс. Возможно, нет прав."),
            _T("Ошибка"), MB_ICONERROR);
        return;
    }

    if (!TerminateProcess(hProc, 0))
    {
        MessageBox(hWndParent,
            _T("Не удалось завершить процесс."),
            _T("Ошибка"), MB_ICONERROR);
        CloseHandle(hProc);
        return;
    }

    CloseHandle(hProc);

    Sleep(200); // даём системе чуть времени удалить процесс
    RefreshProcessList();
}

// ---------------------------------------------------------------------------
// Построить строку со списком потоков процесса
// ---------------------------------------------------------------------------
BOOL BuildThreadListString(DWORD pid, LPTSTR buffer, size_t cchBuffer)
{
    if (!buffer || cchBuffer == 0)
        return FALSE;

    buffer[0] = 0;

    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (hSnap == INVALID_HANDLE_VALUE)
        return FALSE;

    THREADENTRY32 te32;
    te32.dwSize = sizeof(te32);

    if (!Thread32First(hSnap, &te32))
    {
        CloseHandle(hSnap);
        return FALSE;
    }

    BOOL found = FALSE;

    do
    {
        if (te32.th32OwnerProcessID == pid)
        {
            found = TRUE;

            // Попробуем получить приоритет потока
            TCHAR line[128];
            int   thrPrioVal = 0;
            TCHAR thrPrioName[32] = _T("??");

            HANDLE hThread = OpenThread(THREAD_QUERY_INFORMATION, FALSE, te32.th32ThreadID);
            if (hThread)
            {
                thrPrioVal = GetThreadPriority(hThread);
                CloseHandle(hThread);

                switch (thrPrioVal)
                {
                case THREAD_PRIORITY_TIME_CRITICAL: _tcscpy_s(thrPrioName, _T("TimeCritical")); break;
                case THREAD_PRIORITY_HIGHEST:       _tcscpy_s(thrPrioName, _T("Highest"));      break;
                case THREAD_PRIORITY_ABOVE_NORMAL:  _tcscpy_s(thrPrioName, _T("AboveNormal"));  break;
                case THREAD_PRIORITY_NORMAL:        _tcscpy_s(thrPrioName, _T("Normal"));       break;
                case THREAD_PRIORITY_BELOW_NORMAL:  _tcscpy_s(thrPrioName, _T("BelowNormal"));  break;
                case THREAD_PRIORITY_LOWEST:        _tcscpy_s(thrPrioName, _T("Lowest"));       break;
                case THREAD_PRIORITY_IDLE:          _tcscpy_s(thrPrioName, _T("Idle"));         break;
                default:                            _tcscpy_s(thrPrioName, _T("Unknown"));      break;
                }
            }

            _stprintf_s(line, _T("TID: %u, Priority: %s\n"),
                te32.th32ThreadID, thrPrioName);

            if (lstrlen(buffer) + lstrlen(line) + 1 < (int)cchBuffer)
            {
                _tcscat_s(buffer, cchBuffer, line);
            }
            else
            {
                _tcscat_s(buffer, cchBuffer, _T("... (список обрезан)\n"));
                break;
            }
        }

    } while (Thread32Next(hSnap, &te32));

    CloseHandle(hSnap);

    if (!found)
    {
        _tcscpy_s(buffer, cchBuffer,
            _T("У процесса не найдено потоков (или ошибка перечисления)."));
    }

    return TRUE;
}

// ---------------------------------------------------------------------------
// Показать потоки выбранного процесса
// ---------------------------------------------------------------------------
void ShowThreadsForSelectedProcess(HWND hWndParent)
{
    DWORD pid;
    TCHAR name[260];

    if (!GetSelectedProcess(&pid, name, ARRAYSIZE(name)))
    {
        MessageBox(hWndParent, _T("Сначала выберите процесс."),
            _T("Информация"), MB_ICONINFORMATION);
        return;
    }

    TCHAR text[4096];
    if (!BuildThreadListString(pid, text, ARRAYSIZE(text)))
    {
        MessageBox(hWndParent, _T("Не удалось перечислить потоки."),
            _T("Ошибка"), MB_ICONERROR);
        return;
    }

    TCHAR title[512];
    _stprintf_s(title, _T("Потоки процесса \"%s\" (PID = %u)"), name, pid);

    MessageBox(hWndParent, text, title, MB_OK | MB_ICONINFORMATION);
}

// ---------------------------------------------------------------------------
// Обработка клика по заголовку ListView (сортировка)
// ---------------------------------------------------------------------------
void OnListViewColumnClick(int iSubItem)
{
    if (g_SortInfo.column == iSubItem)
    {
        g_SortInfo.ascending = !g_SortInfo.ascending; // инвертируем направление
    }
    else
    {
        g_SortInfo.column = iSubItem;
        g_SortInfo.ascending = TRUE;
    }

    ListView_SortItemsEx(g_hListView, ListViewCompareProc, (LPARAM)&g_SortInfo);
}

// ---------------------------------------------------------------------------
// Функция сравнения для сортировки ListView
// ---------------------------------------------------------------------------
int CALLBACK ListViewCompareProc(LPARAM lParam1, LPARAM lParam2, LPARAM lParamSort)
{
    SORT_INFO* psi = (SORT_INFO*)lParamSort;
    if (!psi || !g_hListView)
        return 0;

    int index1 = (int)lParam1; // для ListView_SortItemsEx это индексы элементов
    int index2 = (int)lParam2;

    int col = psi->column;

    TCHAR text1[128], text2[128];
    ListView_GetItemText(g_hListView, index1, col, text1, ARRAYSIZE(text1));
    ListView_GetItemText(g_hListView, index2, col, text2, ARRAYSIZE(text2));

    int result = 0;

    // Числовые колонки: PID (1), Потоки (2), Память (4)
    if (col == 1 || col == 2 || col == 4)
    {
        unsigned long v1 = _tcstoul(text1, NULL, 10);
        unsigned long v2 = _tcstoul(text2, NULL, 10);

        if (v1 < v2)      result = -1;
        else if (v1 > v2) result = 1;
        else              result = 0;
    }
    else
    {
        result = _tcsicmp(text1, text2);
    }

    if (!psi->ascending)
        result = -result;

    return result;
}

// ---------------------------------------------------------------------------
// Показать контекстное меню для ListView (приоритет процесса)
// ---------------------------------------------------------------------------
void ShowListViewContextMenu(HWND hWndParent, int x, int y)
{
    HMENU hMenu = CreatePopupMenu();
    if (!hMenu)
        return;

    HMENU hPriorityMenu = CreatePopupMenu();
    if (!hPriorityMenu)
    {
        DestroyMenu(hMenu);
        return;
    }

    AppendMenu(hPriorityMenu, MF_STRING, ID_PRIORITY_REALTIME, _T("Реальное время"));
    AppendMenu(hPriorityMenu, MF_STRING, ID_PRIORITY_HIGH, _T("Высокий"));
    AppendMenu(hPriorityMenu, MF_STRING, ID_PRIORITY_ABOVENORMAL, _T("Выше обычного"));
    AppendMenu(hPriorityMenu, MF_STRING, ID_PRIORITY_NORMAL, _T("Обычный"));
    AppendMenu(hPriorityMenu, MF_STRING, ID_PRIORITY_BELOWNORMAL, _T("Ниже обычного"));
    AppendMenu(hPriorityMenu, MF_STRING, ID_PRIORITY_IDLE, _T("Фоновый (Idle)"));

    AppendMenu(hMenu, MF_POPUP, (UINT_PTR)hPriorityMenu, _T("Установить приоритет"));

    TrackPopupMenu(hMenu, TPM_RIGHTBUTTON, x, y, 0, hWndParent, NULL);

    DestroyMenu(hMenu);
}

// ---------------------------------------------------------------------------
// Смена приоритета для выбранного процесса
// ---------------------------------------------------------------------------
void ChangePriorityForSelectedProcess(HWND hWndParent, DWORD priorityClass)
{
    DWORD pid;
    TCHAR name[260];

    if (!GetSelectedProcess(&pid, name, ARRAYSIZE(name)))
    {
        MessageBox(hWndParent, _T("Сначала выберите процесс."),
            _T("Информация"), MB_ICONINFORMATION);
        return;
    }

    // Для REALTIME и HIGH можно добавить дополнительное подтверждение
    if (priorityClass == REALTIME_PRIORITY_CLASS || priorityClass == HIGH_PRIORITY_CLASS)
    {
        if (MessageBox(hWndParent,
            _T("Высокие приоритеты могут сделать систему неотзывчивой.\nПродолжить?"),
            _T("Предупреждение"),
            MB_ICONWARNING | MB_YESNO) != IDYES)
        {
            return;
        }
    }

    if (!SetProcessPriorityClassByPid(pid, priorityClass))
    {
        MessageBox(hWndParent,
            _T("Не удалось изменить приоритет (нет прав?)."),
            _T("Ошибка"), MB_ICONERROR);
        return;
    }

    RefreshProcessList();
}

// ---------------------------------------------------------------------------
// Оконная процедура
// ---------------------------------------------------------------------------
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
        CreateChildControls(hWnd);
        RefreshProcessList();
        return 0;

    case WM_SIZE:
        if (g_hListView && g_hBtnRefresh && g_hBtnKill && g_hBtnThreads)
        {
            RECT rc;
            GetClientRect(hWnd, &rc);

            const int padding = 8;
            const int buttonHeight = 26;
            const int buttonWidth = 120;

            int width = rc.right - rc.left;
            int height = rc.bottom - rc.top;
            int listHeight = height - buttonHeight - 3 * padding;
            if (listHeight < 50)
                listHeight = 50;

            MoveWindow(g_hListView,
                padding, padding,
                width - 2 * padding, listHeight,
                TRUE);

            int yButtons = padding + listHeight + padding;

            MoveWindow(g_hBtnRefresh,
                padding, yButtons,
                buttonWidth, buttonHeight,
                TRUE);

            MoveWindow(g_hBtnKill,
                padding + buttonWidth + padding, yButtons,
                160, buttonHeight,
                TRUE);

            MoveWindow(g_hBtnThreads,
                padding + buttonWidth + padding + 160 + padding,
                yButtons,
                120, buttonHeight,
                TRUE);
        }
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case ID_BTN_REFRESH:
            RefreshProcessList();
            return 0;

        case ID_BTN_KILL:
            KillSelectedProcess(hWnd);
            return 0;

        case ID_BTN_THREADS:
            ShowThreadsForSelectedProcess(hWnd);
            return 0;

        case ID_PRIORITY_REALTIME:
            ChangePriorityForSelectedProcess(hWnd, REALTIME_PRIORITY_CLASS);
            return 0;
        case ID_PRIORITY_HIGH:
            ChangePriorityForSelectedProcess(hWnd, HIGH_PRIORITY_CLASS);
            return 0;
        case ID_PRIORITY_ABOVENORMAL:
            ChangePriorityForSelectedProcess(hWnd, ABOVE_NORMAL_PRIORITY_CLASS);
            return 0;
        case ID_PRIORITY_NORMAL:
            ChangePriorityForSelectedProcess(hWnd, NORMAL_PRIORITY_CLASS);
            return 0;
        case ID_PRIORITY_BELOWNORMAL:
            ChangePriorityForSelectedProcess(hWnd, BELOW_NORMAL_PRIORITY_CLASS);
            return 0;
        case ID_PRIORITY_IDLE:
            ChangePriorityForSelectedProcess(hWnd, IDLE_PRIORITY_CLASS);
            return 0;
        }
        break;

    case WM_NOTIFY:
        if (((LPNMHDR)lParam)->hwndFrom == g_hListView &&
            ((LPNMHDR)lParam)->code == LVN_COLUMNCLICK)
        {
            LPNMLISTVIEW pLV = (LPNMLISTVIEW)lParam;
            OnListViewColumnClick(pLV->iSubItem);
            return 0;
        }
        break;

    case WM_CONTEXTMENU:
        if ((HWND)wParam == g_hListView)
        {
            int x = GET_X_LPARAM(lParam);
            int y = GET_Y_LPARAM(lParam);

            if (x == -1 && y == -1)
            {
                POINT pt;
                GetCursorPos(&pt);
                x = pt.x;
                y = pt.y;
            }

            ShowListViewContextMenu(hWnd, x, y);
            return 0;
        }
        break;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProc(hWnd, message, wParam, lParam);
}
