//
// VarTest.h
//
// Tests for Any types
//
// Copyright (c) 2006, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//

#ifndef VarTest_INCLUDED
#define VarTest_INCLUDED


#include "Poco/Foundation.h"
#include "Poco/Dynamic/Var.h"
#include "Poco/Dynamic/VarIterator.h"
#include "Poco/Exception.h"
#include "CppUnit/TestCase.h"
#include <cmath>
#include <concepts>
#include <limits>
#include <string>
#include <typeinfo>
#include <utility>


POCO_CHECK_MINMAX_MACROS


class VarTest: public CppUnit::TestCase
{
public:
	VarTest(const std::string& name);
	~VarTest();

	void testInt8();
	void testInt16();
	void testInt32();
	void testInt64();
	void testUInt8();
	void testUInt16();
	void testUInt32();
	void testUInt64();
	void testBool();
	void testChar();
	void testFloat();
	void testDouble();
	void testLong();
	void testULong();
	void testLongLong();
	void testULongLong();
	void testEnumType();
	void testString();
	void testUDT();
	void testConversionOperator();
	void testComparisonOperators();
	void testArithmeticOperators();
	void testLimitsInt();
	void testLimitsFloat();
	void testCtor();
	void testIsStruct();
	void testIsArray();
	void testArrayIdxOperator();
	void testDynamicPair();
	void testDynamicStructBasics();
	void testOrderedDynamicStructBasics();
	void testDynamicStructString();
	void testDynamicStructEmptyString();
	void testDynamicStructNoEscapeString();
	void testOrderedDynamicStructString();
	void testDynamicStructInt();
	void testOrderedDynamicStructInt();
	void testArrayToString();
	void testArrayToStringEscape();
	void testStructToString();
	void testOrderedStructToString();
	void testStructToStringEscape();
	void testArrayOfStructsToString();
	void testStructWithArraysToString();
	void testJSONDeserializeString();
	void testJSONDeserializePrimitives();
	void testJSONDeserializeArray();
	void testJSONDeserializeStruct();
	void testJSONRoundtripStruct();
	void testJSONDeserializeComplex();
	void testJSONDeserializeArrayWrongClose();
	void testJSONDeserializeMalformed();
	void testJSONDeserializeNestingLimit();
	void testDate();
	void testUUID();
	void testEmpty();
	void testIterator();
	void testIteratorSwap();
	void testSharedPtr();
	void testVarVisitor();
	void testAssignFromOwnContent();
	void testEmplace();
	void testExtractMutable();
	void testSwap();
	void testOverAlignedValue();
	void testFailedCopyLeavesTargetEmpty();
	void testFailedCopyKeepsTargetValue();
	void testLocalStorage();
	void testCopyOnlyValue();
	void testMoveUsesNothrowCopy();
	void testThrowingHolderConstructorIsNotLocal();
	void testDefaultMoveToOfLocalHolder();
	void testCopyAssignmentPaths();
	void testPlaceholderMarks();
	void testPlaceholderFailedEmplaceLeavesItEmpty();
	void testDerivedHolderIsDestroyed();
	void testContentIsDestroyed();
	void testStringAssignmentKeepsBuffer();
	void testConvertibleRvalueUsesConversion();
	void testMoveDoesNotCopy();
	void testMoveKeepsValue();
	void testStorageSize();
	void testExtractPredefinedTypes();
	void testExtractRejectsSimilarTypes();
	void testExtractTypeWithoutTypeId();
	void testDerivedHolderHasTypeIdOfBase();
	void testPlaceholderTypeId();
	void testTypeIdsAreDistinct();
	void testDerivedHolderDoesNotInheritTypeId();
	void testLongConvertsAtItsWidth();
	void testIntegerToFloatingPointIsExact();
	void testStringToTimeUsesZoneOffset();
	void testEmptyUTF16StringIsFalse();
	void testEpochMicrosecondsOutsideDateTimeRange();
	void testEveryIntegerTypeConvertsToTimeValues();
	void testNegativeEpochToUnsigned();
	void testIsArrayOnlyForContainers();
	void testCharConvertsAsUnsignedByte();
	void testNumbersConvertToUTF16String();
	void testUUIDConvertsToUUID();
	void testTimeValuesKeepFractionalSeconds();
	void testBoolIsNotNumeric();
	void testStringToNumberIsConsistent();
	void testStringToIntegerRange();
	void testInfinityConvertsToFloat();
	void testEnumConvertsAsUnderlyingType();
	void testLongDouble();
	void testLongDoubleToString();
	void testNumericConversionBoundaries();
	void testConstElementAccessDoesNotInsert();
	void testConstElementAccessFromThreads();
	void testStructIterationYieldsMembersInKeyOrder();
	void testIteratorArithmeticAtEnd();
	void testListIteratorMovesInBothDirections();
	void testIteratorIsRandomAccessRange();
	void testElementAccessOnNonContainerThrows();
	void testPairElementAccessByName();
	void testStructValueTypeIsContainerValueType();
	void testStructEraseReturnsNextIterator();
	void testIntStructLookupNamesKey();
	void testStructAtThrowsNamingKey();
	void testStructWithoutTransparentLookupInVar();
	void testStructHeterogeneousLookup();
	void testStructLookupByConvertibleName();
	void testStructFromNameValuePairs();
	void testStructInsertMovesValue();
	void testStructTryEmplaceAndInsertOrAssign();
	void testStructEraseIf();
	void testPairToStringIsConst();
	void testStructAndPairCastMessages();
	void testOperatorReturnTypes();
	void testArithmeticTable();
	void testComparisonTable();
	void testOperatorsWithBuiltinOperand();
	void testArithmeticOfMixedVars();
	void testIntegerArithmeticIsChecked();
	void testDivisionByZero();
	void testModuloOperator();
	void testIncrementAndDecrement();
	void testComparisonOrder();
	void testSortMixedValues();
	void testNumberWithTypeIdOfAnotherLibrary();
	void testCharPointerIsStoredAsString();
	void testStringViewIsStoredAsString();
	void testNullCharPointerThrows();
	void testJSONParseDecodesUnicodeEscapes();
	void testJSONParseRejectsMalformedText();
	void testJSONParseNumbers();
	void testContainerToStringAssigns();
	void testJSONOutputOfUTF16String();
	void testJSONOutputOfNonFiniteNumbers();
	void testJSONRoundTripOfNestedValues();
	void testAppendJSON();
	void testVisitorAcceptsAnyInvocable();
	void testLogicalOperatorsConvertToBool();
	void testJSONOutputOfNegativeZero();
	void testFloatingPointToIntegerTruncates();
	void testLocalDateTimeConvertsToUTC();
	void testTimeStringOutsideDateTimeRange();
	void testVisitorRejectsNullHandler();
	void testIteratorMoveByLowestDifference();
	void testCompareWithEnumerator();
	void testCharIsACharacterInOperators();
	void testCompoundAssignmentKeepsType();
	void testStructKeyAndValueViews();
	void testSequenceIteratorAccessesElementsInPlace();
	void testIteratorWithoutElementsOfVarThrows();

	void setUp();
	void tearDown();
	static CppUnit::Test* suite();

private:
	template <typename S>
	void checkEraseReturnsNextIterator();
	template <typename S>
	void checkAtThrowsNamingKey();
	template <typename S>
	void checkHeterogeneousLookup();
	template <typename S>
	void checkLookupByConvertibleName();
	template <typename S>
	void checkConstructionFromPairs();
	template <typename S>
	void checkInsertMovesValue();
	template <typename S>
	void checkTryEmplaceAndInsertOrAssign();
	template <typename S>
	void checkEraseIf();
	template <typename C>
	void checkSequenceIterator();
	void testGetIdxMustThrow(Poco::Dynamic::Var& a1, std::vector<Poco::Dynamic::Var>::size_type n);
	template<typename T>
	void testGetIdx(const Poco::Dynamic::Var& a1, std::vector<Poco::Dynamic::Var>::size_type n, const T& expectedResult)
	{
		Poco::Dynamic::Var val1 = a1[n];
		assertTrue (val1 == expectedResult);

		const Poco::Dynamic::Var c1 = a1;
		assertTrue (a1 == c1); // silence the compiler
		const Poco::Dynamic::Var cval1 = a1[n];
		assertTrue (cval1 == expectedResult);
	}

	template <typename T>
	void checkMoveKeepsValue(const T& value)
	{
		Poco::Dynamic::Var source = value;
		Poco::Dynamic::Var target(std::move(source));
		assertTrue (source.isEmpty());
		assertTrue (isSameValue(target, value));

		Poco::Dynamic::Var assigned = 1;
		assigned = std::move(target);
		assertTrue (target.isEmpty());
		assertTrue (isSameValue(assigned, value));
	}

	template <typename T>
	[[nodiscard]] static bool isSameValue(const Poco::Dynamic::Var& var, const T& value)
	{
		if (var.type() != typeid(T)) return false;
		if constexpr (std::equality_comparable<T>)
			return var.extract<T>() == value;
		else
			return var.convert<std::string>() == Poco::Dynamic::Var(value).convert<std::string>();
	}

	template <typename T>
	void checkExtractAndConvert(const T& value)
	{
		const Poco::Dynamic::Var var = value;
		assertTrue (var.extract<T>() == value);
		assertTrue (var.convert<T>() == value);
	}

	template <typename T>
	void checkExtractFails(const Poco::Dynamic::Var& var)
	{
		try
		{
			(void) var.extract<T>();
			fail ("extract of a different type must throw");
		}
		catch (Poco::BadCastException&)
		{
		}
	}


	template<typename TL, typename TS>
	void testLimitsSigned()
	{
		TL iMin = std::numeric_limits<TS>::min();
		Poco::Dynamic::Var da = iMin - 1;
		try { (void) da.convert<TS>(); fail("must fail"); }
		catch (Poco::RangeException&) {}

		TL iMax = std::numeric_limits<TS>::max();
		da = iMax + 1;
		try { (void) da.convert<TS>(); fail("must fail"); }
		catch (Poco::RangeException&) {}
	}

	template<typename TL, typename TS>
	void testLimitsFloatToInt()
	{
		Poco::Dynamic::Var da;

		if (std::numeric_limits<TS>::is_signed)
		{
			TL iMin = static_cast<TL>(std::numeric_limits<TS>::min());
			da = iMin * 10;
			try { (void) da.convert<TS>(); fail("must fail"); }
			catch (Poco::RangeException&) {}
		}

		TL iMax = static_cast<TL>(std::numeric_limits<TS>::max());
		da = iMax * 10;
		try { (void) da.convert<TS>(); fail("must fail"); }
		catch (Poco::RangeException&) {}

		// max() + 1 = 2^digits; float and double round max() of the wider types up to it.
		const TL maxPlusOne = std::ldexp(TL{1}, std::numeric_limits<TS>::digits);
		da = maxPlusOne;
		try { (void) da.convert<TS>(); fail("must fail"); }
		catch (Poco::RangeException&) {}

		const TL largest = std::nextafter(maxPlusOne, TL{0});
		da = largest;
		assertEqual (static_cast<TS>(largest), da.convert<TS>());

		const TL lowest = static_cast<TL>(std::numeric_limits<TS>::lowest());
		da = lowest;
		assertEqual (std::numeric_limits<TS>::lowest(), da.convert<TS>());

		// The next value below lowest() converts only if it truncates to lowest().
		const TL below = std::nextafter(lowest, -std::numeric_limits<TL>::infinity());
		da = below;
		if (std::trunc(below) == lowest)
		{
			assertEqual (std::numeric_limits<TS>::lowest(), da.convert<TS>());
		}
		else
		{
			try { (void) da.convert<TS>(); fail("must fail"); }
			catch (Poco::RangeException&) {}
		}

		da = std::numeric_limits<TL>::quiet_NaN();
		try { (void) da.convert<TS>(); fail("must fail"); }
		catch (Poco::RangeException&) {}
	}

	template<typename TS, typename TU>
	void testLimitsSignedUnsigned()
	{
		assertTrue (std::numeric_limits<TS>::is_signed);
		assertTrue (!std::numeric_limits<TU>::is_signed);

		TS iMin = std::numeric_limits<TS>::min();
		Poco::Dynamic::Var dMin = iMin;
		try { (void) dMin.convert<TU>(); fail("must fail"); }
		catch (Poco::RangeException&) {}

		if constexpr (sizeof(TS) == sizeof(TU))
		{
			TU iMax = std::numeric_limits<TU>::max();
			Poco::Dynamic::Var dMax = iMax;
			try { (void) dMax.convert<TS>(); fail("must fail"); }
			catch (Poco::RangeException&) {}
		}
	}

	template<typename TL, typename TS>
	void testLimitsUnsigned()
	{
		TL iMax = std::numeric_limits<TS>::max();
		Poco::Dynamic::Var da = iMax + 1;
		try { (void) da.convert<TS>(); fail("must fail"); }
		catch (Poco::RangeException&) {}
	}

	template <typename T>
	void testEmptyComparisons()
	{
		Poco::Dynamic::Var da;
		T val = 0;

		assertTrue (da != val);
		assertTrue (val != da);
		assertTrue (!(val == da));
		assertTrue (!(da == val));
		assertTrue (da < val);
		assertTrue (!(val < da));
		assertTrue (!(da > val));
		assertTrue (val > da);
		assertTrue (da <= val);
		assertTrue (!(val <= da));
		assertTrue (!(da >= val));
		assertTrue (val >= da);
	}

	template <typename C>
	void testContainerIterator()
	{
		C cont;
		Poco::Dynamic::Var arr(cont);
		int counter = 0;

		// test empty
		assertTrue (arr.size() == 0);
		Poco::Dynamic::Var::Iterator it = arr.begin();
		Poco::Dynamic::Var::Iterator end = arr.end();

		for (; it != end; ++it)
		{
			*it = ++counter;
		}
		assertTrue(counter == 0);

		// test non-empty
		cont.push_back(1);
		cont.push_back("2");
		cont.push_back(3.5);
		arr = cont;
		assertTrue (arr.size() == 3);
		it = arr.begin();
		end = arr.end();
		counter = 0;
		for (; it != end; ++it)
		{
			switch (++counter)
			{
			case 1:
				assertTrue (*it == 1);
				break;
			case 2:
				assertTrue (*it == "2");
				break;
			case 3:
				assertTrue (*it == 3.5);
				break;
			default:
				fail ("must fail - wrong size");
			}
		}
	}
};


#endif // VarTest_INCLUDED
