// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila 

// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.

// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.

// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

#include <stdlib.h>
#include <string.h>
#ifdef __BORLANDC__
// bcc32 uses 2-arg wcstok; rewrite 3-arg calls to 2-arg at preprocessor level.
// Per C standard, a macro is not recursively expanded in its own replacement
// text, so the inner wcstok(s,d) resolves to the real bcc32 runtime function.
#define wcstok(s, d, ctx) wcstok(s, d)
#endif

// Tarkistaa, löytyykö kokonaisluku wide-merkkijonona annetusta luettelosta.
// val: etsittävä arvo, lst: välilyönti/pilkku/puolipiste/tabulaattori-eroteltu wide-merkkijono luvuista.
// Palauttaa löydetyn alkion järjestysnumeron (0-pohjainen) tai -1 jos ei löydy.
int IntInList(const int val, const wchar_t * const lst)
{
	wchar_t *ctx = NULL;
	wchar_t *p, list[200];
	int k = 0;

	wcsncpy(list, lst, sizeof(list)/sizeof(wchar_t)-1);
	list[sizeof(list)/sizeof(wchar_t)-1] = 0;
	p = wcstok(list, L" ,;\t", &ctx);
	while (p) {
		if (val == _wtoi(p))
			return(k);
		p = wcstok(NULL, L" ,;\t", &ctx);
		k++;
		}
	return(-1);
}
