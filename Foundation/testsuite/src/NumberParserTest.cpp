//
// NumberParserTest.cpp
//
// Copyright (c) 2004-2006, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//


#include "NumberParserTest.h"
#include "CppUnit/TestCaller.h"
#include "CppUnit/TestSuite.h"
#include "Poco/Exception.h"
#include "Poco/Types.h"
#include "Poco/Format.h"
#include "Poco/MemoryStream.h"
#include "Poco/Stopwatch.h"
#include <iostream>
#include <iomanip>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <string>


using Poco::NumberParser;
using Poco::NumberFormatter;
using Poco::SyntaxException;
using Poco::Int8;
using Poco::UInt8;
using Poco::Int16;
using Poco::UInt16;
using Poco::Int32;
using Poco::UInt32;
#if defined(POCO_HAVE_INT64)
using Poco::Int64;
using Poco::UInt64;
#endif
using Poco::format;
using Poco::decimalSeparator;
using Poco::thousandSeparator;


namespace {


class NumericLocale
	/// Sets LC_NUMERIC to the first of the given locales that is available and
	/// restores the previous one when it is destroyed.
{
public:
	explicit NumericLocale(std::initializer_list<const char*> names);
	~NumericLocale();

	NumericLocale() = delete;
	NumericLocale(const NumericLocale&) = delete;
	NumericLocale& operator = (const NumericLocale&) = delete;

	[[nodiscard]] bool isSet() const;
		/// Returns true if one of the locales was set.

private:
	std::string _previous;
	bool _set = false;
};


NumericLocale::NumericLocale(std::initializer_list<const char*> names):
	_previous(std::setlocale(LC_NUMERIC, nullptr))
{
	for (const char* name: names)
	{
		if (std::setlocale(LC_NUMERIC, name) != nullptr)
		{
			_set = true;
			break;
		}
	}
}


NumericLocale::~NumericLocale()
{
	std::setlocale(LC_NUMERIC, _previous.c_str());
}


bool NumericLocale::isSet() const
{
	return _set;
}


} // namespace


NumberParserTest::NumberParserTest(const std::string& name): CppUnit::TestCase(name)
{
}


NumberParserTest::~NumberParserTest()
{
}


void NumberParserTest::testParse()
{
	std::string sep(".,");

	for (int i = 0; i < 2; ++i)
	{
		char ts = sep[i];

		assertEqual (NumberParser::parse("123"), 123);
		assertEqual (NumberParser::parse(format("123%c456", ts), ts), 123456);
		assertEqual (NumberParser::parse(format("1%c234%c567", ts, ts), ts), 1234567);
	}

	assertTrue (NumberParser::parse("+123") == 123);
	assertTrue (NumberParser::parse("-123") == -123);
	assertTrue (NumberParser::parse("0") == 0);
	assertTrue (NumberParser::parse("000") == 0);
	assertTrue (NumberParser::parse("0123") == 123);
	assertTrue (NumberParser::parse("+0123") == 123);
	assertTrue (NumberParser::parse("-0123") == -123);
	assertTrue (NumberParser::parseUnsigned("123") == 123);
	assertTrue (NumberParser::parseHex("12AB") == 0x12ab);
	assertTrue (NumberParser::parseHex("0x12AB") == 0x12ab);
	assertTrue (NumberParser::parseHex("0X12AB") == 0x12ab);
	assertTrue (NumberParser::parseHex("00") == 0);
	assertTrue (NumberParser::parseOct("123") == 0123);
	assertTrue (NumberParser::parseOct("0123") == 0123);
	assertTrue (NumberParser::parseOct("0") == 0);
	assertTrue (NumberParser::parseOct("000") == 0);

	assertTrue (NumberParser::parseBool("0") == false);
	assertTrue (NumberParser::parseBool("FALSE") == false);
	assertTrue (NumberParser::parseBool("no") == false);
	assertTrue (NumberParser::parseBool("1") == true);
	assertTrue (NumberParser::parseBool("True") == true);
	assertTrue (NumberParser::parseBool("YeS") == true);

#if defined(POCO_HAVE_INT64)
	assertTrue (NumberParser::parse64("123") == 123);
	assertTrue (NumberParser::parse64("-123") == -123);
	assertTrue (NumberParser::parse64("0123") == 123);
	assertTrue (NumberParser::parse64("-0123") == -123);
	assertTrue (NumberParser::parseUnsigned64("123") == 123);
	assertTrue (NumberParser::parseHex64("12AB") == 0x12ab);
	assertTrue (NumberParser::parseOct64("123") == 0123);
	assertTrue (NumberParser::parseOct64("0123") == 0123);
#endif

	unsigned int u;
	assertFalse (NumberParser::tryParseHex("1,000", u));

	int i;
	assertTrue (NumberParser::tryParse("1,000", i));

#ifndef POCO_NO_FPENVIRONMENT
	for (int i = 0; i < 2; ++i)
	{
		char ts = sep[i];
		for (int j = 0; j < 2; ++j)
		{
			char dp = sep[j];
			if (ts == dp) continue;

			assertEqualDelta(1.0, NumberParser::parseFloat(format("1", dp), dp, ts), 0.01);
			assertEqualDelta(0.0, NumberParser::parseFloat(format("0%c0", dp), dp, ts), 0.01);
			assertEqualDelta(0., NumberParser::parseFloat(format("0%c0", dp), dp, ts), 0.01);
			assertEqualDelta(.0, NumberParser::parseFloat(format("0%c0", dp), dp, ts), 0.01);
			assertEqualDelta(12.34, NumberParser::parseFloat(format("12%c34", dp), dp, ts), 0.01);
			assertEqualDelta(12.34, NumberParser::parseFloat(format("12%c34f", dp), dp, ts), 0.01);
			assertEqualDelta(12.34, NumberParser::parseFloat(format("12%c34", dp), dp, ts), 0.01);
			assertEqualDelta(-12.34, NumberParser::parseFloat(format("-12%c34", dp), dp, ts), 0.01);
			assertEqualDelta(.34, NumberParser::parseFloat(format("%c34", dp), dp, ts), 0.01);
			assertEqualDelta(-.34, NumberParser::parseFloat(format("-%c34", dp), dp, ts), 0.01);
			assertEqualDelta(12., NumberParser::parseFloat(format("12%c", dp), dp, ts), 0.01);
			assertEqualDelta(-12., NumberParser::parseFloat(format("-12%c", dp), dp, ts), 0.01);
			assertEqualDelta(12, NumberParser::parseFloat("12", dp, ts), 0.01);
			assertEqualDelta(-12, NumberParser::parseFloat("-12", dp, ts), 0.01);
			assertEqualDelta(12.34, NumberParser::parseFloat(format("12%c3456789012345678901234567890", dp), dp, ts), 0.01);

			assertEqualDelta(1234.3456789, NumberParser::parseFloat(format("1%c234%c3456789012345678901234567890", ts, dp), dp, ts), 0.00000001);
			assertEqualDelta(12345.3456789, NumberParser::parseFloat(format("12%c345%c3456789012345678901234567890", ts, dp), dp, ts), 0.00000001);
			assertEqualDelta(123456.3456789, NumberParser::parseFloat(format("123%c456%c3456789012345678901234567890", ts, dp), dp, ts), 0.00000001);
			assertEqualDelta(1234567.3456789, NumberParser::parseFloat(format("1%c234%c567%c3456789012345678901234567890", ts, ts, dp), dp, ts), 0.00000001);
			assertEqualDelta(12345678.3456789, NumberParser::parseFloat(format("12%c345%c678%c3456789012345678901234567890", ts, ts, dp), dp, ts), 0.00000001);
			assertEqualDelta(123456789.3456789, NumberParser::parseFloat(format("123%c456%c789%c3456789012345678901234567890", ts, ts, dp), dp, ts), 0.00000001);

			if ((std::numeric_limits<double>::max() / 10) < 1.23456e10)
				fail ("test value larger than max value for this platform");
			else
			{
				double d = 1.234e100;
				assertEqualDelta(d, NumberParser::parseFloat(format("1%c234e100", dp), dp, ts), 0.01);
				assertEqualDelta(d, NumberParser::parseFloat(format("1%c234E+100", dp), dp, ts), 0.01);

				d = 1.234e-100;
				assertEqualDelta(d, NumberParser::parseFloat(format("1%c234E-100", dp), dp, ts), 0.01);

				d = -1.234e100;
				assertEqualDelta(d, NumberParser::parseFloat(format("-1%c234e+100", dp), dp, ts), 0.01);
				assertEqualDelta(d, NumberParser::parseFloat(format("-1%c234E100", dp), dp, ts), 0.01);

				d = 1234.234e-100;
				assertEqualDelta(d, NumberParser::parseFloat(format("1%c234%c234e-100", ts, dp), dp, ts), 0.01);
				d = 12345.234e-100;
				assertEqualDelta(d, NumberParser::parseFloat(format("12%c345%c234e-100", ts, dp), dp, ts), 0.01);
				d = 123456.234e-100;
				assertEqualDelta(d, NumberParser::parseFloat(format("123%c456%c234e-100", ts, dp), dp, ts), 0.01);

				d = -1234.234e-100;
				assertEqualDelta(d, NumberParser::parseFloat(format("-1%c234%c234e-100", ts, dp), dp, ts), 0.01);
				d = -12345.234e-100;
				assertEqualDelta(d, NumberParser::parseFloat(format("-12%c345%c234e-100", ts, dp), dp, ts), 0.01);
				d = -123456.234e-100;
				assertEqualDelta(d, NumberParser::parseFloat(format("-123%c456%c234e-100", ts, dp), dp, ts), 0.01);
			}

			double d = 12.34e-10;
			assertEqualDelta(d, NumberParser::parseFloat(format("12%c34e-10", dp), dp, ts), 0.01);
			assertEqualDelta(-12.34, NumberParser::parseFloat(format("-12%c34", dp), dp, ts), 0.01);

			assertEqualDelta(12.34, NumberParser::parseFloat(format("12%c34", dp), dp, ts), 0.01);
		}
	}
#endif // POCO_NO_FPENVIRONMENT
}


void NumberParserTest::testLimits()
{
	assertTrue (testUpperLimit<Int8>());
	assertTrue (testLowerLimit<Int8>());
	assertTrue (testUpperLimit<UInt8>());
	assertTrue (testUpperLimit<Int16>());
	assertTrue (testLowerLimit<Int16>());
	assertTrue (testUpperLimit<UInt16>());
	assertTrue (testUpperLimit<Int32>());
	assertTrue (testLowerLimit<Int32>());
	assertTrue (testUpperLimit<UInt32>());

#if defined(POCO_HAVE_INT64)
	assertTrue (testUpperLimit64<Int64>());
	assertTrue (testLowerLimit64<Int64>());
	assertTrue (testUpperLimit64<UInt64>());
#endif

	Poco::Int64 val1, val2;
	// smallest 64-bit int is actually -9223372036854775808
	// but the sign and number are parsed as two tokens,
	// resulting in compiler warning, for explanation see
	// https://gcc.gnu.org/bugzilla/show_bug.cgi?id=52661
	(void) NumberParser::tryParse64("-9223372036854775807", val1);
	(void) NumberParser::tryParse64("9223372036854775807", val2);
	assertTrue (val1 == -9223372036854775807LL);
	assertTrue (val2 == 9223372036854775807LL);
	int i;
	assertFalse (NumberParser::tryParse("-9223372036854775807", i));
	assertFalse (NumberParser::tryParse("9223372036854775807", i));
}


void NumberParserTest::testParseError()
{
	char dp = decimalSeparator();
	if (dp == 0) dp = '.';
	char ts = thousandSeparator();
	if (ts == 0) ts = ',';
	assertTrue (dp != ts);

	try
	{
		(void) NumberParser::parse("");
		(void) NumberParser::parseBool("");
		failmsg("must throw SyntaxException");
	} catch (SyntaxException&) { }

	try
	{
		(void) NumberParser::parse(" ");
		(void) NumberParser::parseBool(" ");
		failmsg("must throw SyntaxException");
	} catch (SyntaxException&) { }

	// Leading whitespace is accepted (stripped before parsing)
	{
		int ws = 0;
		assertTrue(NumberParser::tryParse(" 123", ws));
		assertEqual(123, ws);
	}

	try
	{
		(void) NumberParser::parse("1 1");
		(void) NumberParser::parseBool("");
		failmsg("must throw SyntaxException");
	} catch (SyntaxException&) { }

	try
	{
		(void) NumberParser::parse("asd");
		(void) NumberParser::parseBool("asd");
		failmsg("must throw SyntaxException");
	} catch (SyntaxException&) { }

	try
	{
		(void) NumberParser::parseUnsigned("a123");
		failmsg("must throw SyntaxException");
	} catch (SyntaxException&) { }

	try
	{
		(void) NumberParser::parse("+-123");
		failmsg("must throw SyntaxException");
	} catch (SyntaxException&) { }

	try
	{
		(void) NumberParser::parseUnsigned("-123");
		failmsg("must throw SyntaxException");
	} catch (SyntaxException&) { }

	try
	{
		(void) NumberParser::parseHex("z23");
		failmsg("must throw SyntaxException");
	} catch (SyntaxException&) { }

	try
	{
		(void) NumberParser::parseHex("23z");
		failmsg("must throw SyntaxException");
	} catch (SyntaxException&) { }

#if defined(POCO_HAVE_INT64)

	try
	{
		(void) NumberParser::parse64("1.5");
		failmsg("must throw SyntaxException");
	}
	catch (SyntaxException& e)
	{
		assertMessageEqual("Not a valid integer: '1.5'", e.message());
	}

	try
	{
		(void) NumberParser::parse64("asd");
		failmsg("must throw SyntaxException");
	} catch (SyntaxException&) { }

	try
	{
		(void) NumberParser::parseUnsigned64("");
		failmsg("must throw SyntaxException");
	} catch (SyntaxException&) { }

	try
	{
		(void) NumberParser::parseHex64("zaz");
		failmsg("must throw SyntaxException");
	} catch (SyntaxException&) { }

	try
	{
		(void) NumberParser::parseHex64("12345z");
		failmsg("must throw SyntaxException");
	} catch (SyntaxException&) { }

	try
	{
		(void) NumberParser::parseHex64(format("123%c45", ts));
		failmsg("must throw SyntaxException");
	} catch (SyntaxException&) { }

#endif // POCO_HAVE_INT64

#ifndef POCO_NO_FPENVIRONMENT
	try
	{
		(void) NumberParser::parseFloat(format("a12%c3", dp));
		failmsg("must throw SyntaxException");
	} catch (SyntaxException&) { }
#endif // POCO_NO_FPENVIRONMENT

	try
	{
		const char test[] = { char(-23), char(-108), char(-103), char(-24), char(-81), char(-81), 0 };
		(void) Poco::NumberParser::parse(test);
		failmsg("must throw SyntaxException");
	} catch (SyntaxException&) { }
}


void NumberParserTest::testParseErrorMessages()
{
	const std::string OCTAL_MESSAGE = "Not a valid octal integer: '9'";

	try
	{
		(void) NumberParser::parse("2x ");
		failmsg("must throw SyntaxException");
	}
	catch (SyntaxException& e)
	{
		assertMessageEqual("Not a valid integer: '2x '", e.message());
	}

	try
	{
		(void) NumberParser::parse("");
		failmsg("must throw SyntaxException");
	}
	catch (SyntaxException& e)
	{
		assertMessageEqual("Not a valid integer: ''", e.message());
	}

	try
	{
		(void) NumberParser::parseUnsigned(" ");
		failmsg("must throw SyntaxException");
	}
	catch (SyntaxException& e)
	{
		assertMessageEqual("Not a valid unsigned integer: ' '", e.message());
	}

	try
	{
		(void) NumberParser::parseHex("xyz");
		failmsg("must throw SyntaxException");
	}
	catch (SyntaxException& e)
	{
		assertMessageEqual("Not a valid hexadecimal integer: 'xyz'", e.message());
	}

	try
	{
		(void) NumberParser::parseOct("9");
		failmsg("must throw SyntaxException");
	}
	catch (SyntaxException& e)
	{
		assertMessageEqual(OCTAL_MESSAGE, e.message());
	}

	try
	{
		(void) NumberParser::parseFloat("abc");
		failmsg("must throw SyntaxException");
	}
	catch (SyntaxException& e)
	{
		assertMessageEqual("Not a valid floating-point number: 'abc'", e.message());
	}

	try
	{
		(void) NumberParser::parseBool("maybe");
		failmsg("must throw SyntaxException");
	}
	catch (SyntaxException& e)
	{
		assertMessageEqual("Not a valid bool number: 'maybe'", e.message());
	}

#if defined(POCO_HAVE_INT64)

	try
	{
		(void) NumberParser::parseUnsigned64("-1");
		failmsg("must throw SyntaxException");
	}
	catch (SyntaxException& e)
	{
		assertMessageEqual("Not a valid unsigned integer: '-1'", e.message());
	}

	try
	{
		(void) NumberParser::parseHex64("g1");
		failmsg("must throw SyntaxException");
	}
	catch (SyntaxException& e)
	{
		assertMessageEqual("Not a valid hexadecimal integer: 'g1'", e.message());
	}

	try
	{
		(void) NumberParser::parseOct64("9");
		failmsg("must throw SyntaxException");
	}
	catch (SyntaxException& e)
	{
		assertMessageEqual(OCTAL_MESSAGE, e.message());
	}

#endif // POCO_HAVE_INT64
}


void NumberParserTest::testWhiteSpaceAroundNumbers()
{
	assertEqual (7, NumberParser::parse("7 "));
	assertEqual (-7, NumberParser::parse("\t-7\n"));
	assertEqual (1000, NumberParser::parse(" 1,000 "));
	assertEqual (7u, NumberParser::parseUnsigned(" 7 "));
	assertEqual (0x1Fu, NumberParser::parseHex("1F "));
	assertEqual (0x1Fu, NumberParser::parseHex(" 0x1F\t"));
	assertEqual (017u, NumberParser::parseOct(" 17 "));
#if defined(POCO_HAVE_INT64)
	assertTrue (NumberParser::parse64(" -5000000000 ") == -5000000000LL);
	assertTrue (NumberParser::parseUnsigned64("5000000000 ") == 5000000000ULL);
	assertTrue (NumberParser::parseHex64("0X1F ") == 0x1F);
	assertTrue (NumberParser::parseOct64("17 ") == 017);
#endif
#ifndef POCO_NO_FPENVIRONMENT
	assertEqual (1.5, NumberParser::parseFloat(" 1.5 "));
#endif

	int i = 0;
	assertFalse (NumberParser::tryParse("1 1", i));
	assertFalse (NumberParser::tryParse("- 7", i));
	assertFalse (NumberParser::tryParse(" ", i));
	unsigned u = 0;
	assertFalse (NumberParser::tryParseHex("0x 1F", u));
	assertFalse (NumberParser::tryParseHex("0x ", u));
	assertFalse (NumberParser::tryParseOct("1 7", u));
}


void NumberParserTest::testFloatSuffix()
{
#ifndef POCO_NO_FPENVIRONMENT
	assertEqual (1.5, NumberParser::parseFloat("1.5f"));
	assertEqual (1.5, NumberParser::parseFloat("1.5F"));
	assertEqual (-0.5, NumberParser::parseFloat(" -0.5f "));
	assertEqual (1000.0, NumberParser::parseFloat("1e3f"));
	assertEqual (2.0, NumberParser::parseFloat("2f"));
	assertEqual (1.0, NumberParser::parseFloat("1.f"));
	assertEqual (1.5, NumberParser::parseFloat("1,5f", ',', '.'));

	double d = 0;
	assertFalse (NumberParser::tryParseFloat("1f5", d));
	assertFalse (NumberParser::tryParseFloat("f1", d));
	assertFalse (NumberParser::tryParseFloat("1.2ff", d));
	assertFalse (NumberParser::tryParseFloat("1.5 f", d));
	assertFalse (NumberParser::tryParseFloat("1.5fF", d));
	assertFalse (NumberParser::tryParseFloat("f", d));
	assertFalse (NumberParser::tryParseFloat("inf", d));
#endif

	int i = 0;
	assertFalse (NumberParser::tryParse("7f", i));
	unsigned u = 0;
	assertFalse (NumberParser::tryParseUnsigned("7f", u));
	assertFalse (NumberParser::tryParseOct("7f", u));
	assertEqual (0x7Fu, NumberParser::parseHex("7f"));
#if defined(POCO_HAVE_INT64)
	Int64 i64 = 0;
	assertFalse (NumberParser::tryParse64("7f", i64));
	UInt64 u64 = 0;
	assertFalse (NumberParser::tryParseUnsigned64("7F", u64));
#endif
}


void NumberParserTest::testFloatSignAndRange()
{
#ifndef POCO_NO_FPENVIRONMENT
	assertEqual (1.5, NumberParser::parseFloat("+1.5"));
	assertEqual (1.5, NumberParser::parseFloat(" +1.5 "));
	double d = 0;
	assertFalse (NumberParser::tryParseFloat("+-1.5", d));
	assertFalse (NumberParser::tryParseFloat("-+1.5", d));
	assertFalse (NumberParser::tryParseFloat("++1.5", d));
	assertFalse (NumberParser::tryParseFloat("+", d));

	d = NumberParser::parseFloat("1.5e-400");
	assertTrue (d == 0 && !std::signbit(d));
	d = NumberParser::parseFloat("-1.5e-400");
	assertTrue (d == 0 && std::signbit(d));
	assertFalse (NumberParser::tryParseFloat("1.5e400", d));
	assertFalse (NumberParser::tryParseFloat("-1.5e400", d));

	float f = 1;
	assertTrue (Poco::strToFloat("1e-50", f));
	assertTrue (f == 0 && !std::signbit(f));
	assertFalse (Poco::strToFloat("1e40", f));
	assertTrue (std::isinf(Poco::strToFloat("-1e40")));
#endif
}


void NumberParserTest::testFloatRangeIgnoresLocale()
{
#ifndef POCO_NO_FPENVIRONMENT
	// The names with a hyphen are the Windows names.
	const NumericLocale locale({"de_DE.UTF-8", "en_DK.UTF-8", "fr_FR.UTF-8", "de_DE.utf8", "en_DK.utf8", "de-DE", "fr-FR"});
	if (!locale.isSet() || std::string(std::localeconv()->decimal_point) != ",")
	{
		warnmsg("no locale with a decimal comma is available, skipping test");
		return;
	}
	double d = 1;
	assertFalse (NumberParser::tryParseFloat("1.5e400", d));
	assertFalse (NumberParser::tryParseFloat("-1.5e400", d));
	assertTrue (NumberParser::tryParseFloat("1.5e-400", d));
	assertTrue (d == 0);
	assertEqual (1.5, NumberParser::parseFloat("1.5"));
#endif
}


void NumberParserTest::setUp()
{
}


void NumberParserTest::tearDown()
{
}


CppUnit::Test* NumberParserTest::suite()
{
	CppUnit::TestSuite* pSuite = new CppUnit::TestSuite("NumberParserTest");

	CppUnit_addTest(pSuite, NumberParserTest, testParse);
	CppUnit_addTest(pSuite, NumberParserTest, testLimits);
	CppUnit_addTest(pSuite, NumberParserTest, testParseError);
	CppUnit_addTest(pSuite, NumberParserTest, testParseErrorMessages);
	CppUnit_addTest(pSuite, NumberParserTest, testWhiteSpaceAroundNumbers);
	CppUnit_addTest(pSuite, NumberParserTest, testFloatSuffix);
	CppUnit_addTest(pSuite, NumberParserTest, testFloatSignAndRange);
	CppUnit_addTest(pSuite, NumberParserTest, testFloatRangeIgnoresLocale);

	return pSuite;
}
