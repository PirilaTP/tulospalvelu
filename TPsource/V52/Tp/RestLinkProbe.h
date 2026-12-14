// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// REST API, phase 5 batch 1: the data transfer links of the program as
// rest::LinkSample (V-STA-4, V-VKA-1..5, decision 151). Shared by the HK
// and relay adapters: include after HkDeclare.h or VDeclare.h, which
// declare the link arrays under the same names. Reads the arrays without
// a lock, as the program's Status form does; each value is one word.
// The peer heard time and the opening message come from Tp/TpComY.cpp.

#ifndef RESTLINKPROBE_DEFINED
#define RESTLINKPROBE_DEFINED

#include <string>
#include <vector>
#include "RestEntry.h"

extern volatile long yhtKuultuMs[MAX_LAHPORTTI];
extern volatile int yhtKuultuLkm[MAX_LAHPORTTI];
extern volatile int yhtAlkuSaatu[MAX_LAHPORTTI];
extern volatile int yhtAlkuVaihe[MAX_LAHPORTTI];
extern volatile int yhtAlkuNrec[MAX_LAHPORTTI];
extern volatile int yhtAlkuHylatty[MAX_LAHPORTTI];

namespace restprobe {

inline std::string ascii(const wchar_t *s)
{
	std::string o;
	for (; s && *s && o.size() < 64; s++)
		o += (*s > 32 && *s < 127) ? (char)*s : '?';
	return o;
}

inline std::string num(long v)
{
	char b[16];
	sprintf(b, "%ld", v);
	return b;
}

// Every open link, and every link that was configured but is not open.
inline void links(std::vector<rest::LinkSample> &out)
{
	out.clear();
	long now = mstimer();
	for (int cn = 0; cn < maxyhteys && cn < MAX_LAHPORTTI; cn++) {
		int t = comtype[cn];
		if (!comopen[cn] && !lahcom[cn] && !vastcom[cn])
			continue;
		rest::LinkSample l;
		l.index = cn + 1;
		bool tcp = false;
		switch (t) {
			case comtpRS:
				l.type = "serial";
				l.target = "COM" + num(portti[cn]);
				break;
			case comtpUDP:
			case comtpUDPSTREAM:
				l.type = "udp";
				break;
			case comtpTCP:
				l.type = "tcp";
				tcp = true;
				break;
			case comtpTCPSRV:
				l.type = "tcp-server";
				tcp = true;
				break;
			case comtpTCPXML:
			case comtpTCPSRVXML:
				l.type = "tcp-xml";
				l.full = false;
				tcp = true;
				break;
			case comtpTCPLOKI:
				l.type = "tcp-log";
				l.full = false;
				tcp = true;
				break;
			case comtpTCPIMPORT:
				l.type = "tcp-import";
				l.full = false;
				tcp = true;
				break;
			default:
				l.type = "other";
				l.full = false;
				break;
		}
		if (t != comtpRS && ipparam[cn].destaddr[0]) {
			l.target = ascii(ipparam[cn].destaddr);
			if (ipparam[cn].destport)
				l.target += ":" + num(ipparam[cn].destport);
		}
		l.open = comopen[cn] && (!tcp || yhteys_on[cn]);
		l.sends = lahcom[cn] != 0;
		l.receives = vastcom[cn] != 0;
		if (lahkellovain[cn] || lahec[cn] == 2)
			l.full = false;
		l.queued = lahettamatta(cn) + lah_alku[cn];
		l.sent = cjens[cn];
		if (yhtKuultuLkm[cn]) {
			long ago = now - yhtKuultuMs[cn];
			l.heardAgoMs = ago < 0 ? 0 : ago;
		}
		if (yhtAlkuSaatu[cn]) {
			l.peerStage = yhtAlkuVaihe[cn];
			l.peerRecords = yhtAlkuNrec[cn];
			l.refused = yhtAlkuHylatty[cn] != 0;
		}
		out.push_back(l);
	}
}

} // namespace restprobe

#endif
