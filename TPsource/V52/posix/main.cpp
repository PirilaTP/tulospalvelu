// main() of the POSIX build: the programs start from wmain(), as on Windows.

#include <windows.h>

#include <clocale>
#include <string>
#include <vector>

extern int wmain(int argc, wchar_t *argv[]);

int main(int argc, char *argv[])
{
	// Character classes and case for all of Unicode (towupper(L'ä') == L'Ä', as on
	// Windows); numbers stay in the C locale, with a decimal point.
	if (!setlocale(LC_CTYPE, "C.UTF-8") && !setlocale(LC_CTYPE, "C.utf8"))
		setlocale(LC_CTYPE, "en_US.UTF-8");

	std::vector<std::wstring> args(argc);
	std::vector<wchar_t *> wargv(argc + 1);
	for (int i = 0; i < argc; i++) {
		int n = MultiByteToWideChar(CP_UTF8, 0, argv[i], -1, NULL, 0);
		args[i].resize(n);
		MultiByteToWideChar(CP_UTF8, 0, argv[i], -1, &args[i][0], n);
		wargv[i] = &args[i][0];
	}
	wargv[argc] = NULL;
	return wmain(argc, wargv.data());
}
