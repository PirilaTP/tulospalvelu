// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// Tp/PrintReadOnly.h: the rank table of the read-only print mode
// (V-TLS-2). The pipeline itself is tested in Tests/core
// (HkPrintReadOnlyTests.cpp, VPrintReadOnlyTests.cpp).

#include "doctest.h"
#include "PrintReadOnly.h"

TEST_CASE("PrintReadOnly: one owner thread, nested scopes")
{
	tp::PrintReadOnly p;
	CHECK_FALSE(p.engaged());
	CHECK_FALSE(p.active(7));
	CHECK_FALSE(p.begin(0));           // no thread id
	CHECK(p.begin(7));
	CHECK(p.engaged());
	CHECK(p.active(7));
	CHECK_FALSE(p.active(8));
	CHECK_FALSE(p.active(0));
	CHECK_FALSE(p.begin(8));           // another thread is refused
	CHECK(p.begin(7));                 // nested in the owner
	p.end(8);                          // not the owner: ignored
	CHECK(p.active(7));
	p.end(7);
	CHECK(p.active(7));                // still one level
	p.end(7);
	CHECK_FALSE(p.engaged());
	CHECK(p.begin(8));                 // free again
	p.end(8);
	p.end(8);                          // extra end: ignored
	CHECK_FALSE(p.engaged());
}

TEST_CASE("PrintReadOnly: ranks are stored and cleared at the outer end")
{
	tp::PrintReadOnly p;
	REQUIRE(p.begin(1));
	int v = -5;
	CHECK_FALSE(p.get(3, 0, &v));
	CHECK(v == -5);
	p.set(3, 0, 2);
	p.set(3, 2, 0);                    // rank 0 is a value (no rank)
	p.set(10, 1, 4);
	p.set(3, 0, 1);                    // overwrite
	p.set(-1, 0, 1);                   // ignored
	p.set(1, -1, 1);
	p.set(1, 0, -1);
	CHECK(p.entries() == 3);
	CHECK(p.indexes() == 3);
	CHECK(p.get(3, 0, &v));
	CHECK(v == 1);
	CHECK(p.get(3, 2, &v));
	CHECK(v == 0);
	CHECK(p.get(10, 1, &v));
	CHECK(v == 4);
	CHECK_FALSE(p.get(3, 1, &v));
	CHECK_FALSE(p.get(11, 1, &v));
	CHECK_FALSE(p.get(3, 3, &v));
	CHECK_FALSE(p.get(-1, 0, &v));
	CHECK(p.get(3, 0, 0));             // null out pointer allowed

	REQUIRE(p.begin(1));
	p.end(1);
	CHECK(p.entries() == 3);           // inner end keeps the table
	p.end(1);
	CHECK(p.entries() == 0);
	CHECK(p.indexes() == 0);
	CHECK_FALSE(p.get(3, 0, &v));
}

TEST_CASE("PrintReadOnlyScope: releases the mode and reports a refusal")
{
	tp::PrintReadOnly p;
	{
		tp::PrintReadOnlyScope a(p, 5);
		CHECK(a.ok());
		p.set(1, 1, 1);
		{
			tp::PrintReadOnlyScope b(p, 6);
			CHECK_FALSE(b.ok());
		}
		CHECK(p.active(5));            // the refused scope did not end it
		CHECK(p.entries() == 1);
	}
	CHECK_FALSE(p.engaged());
	CHECK(p.entries() == 0);
}
