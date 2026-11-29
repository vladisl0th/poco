//
// VarTest.cpp
//
// Copyright (c) 2006, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//


#include "VarTest.h"
#include "ValueTestTypes.h"
#include "CppUnit/TestCaller.h"
#include "CppUnit/TestSuite.h"
#include "Poco/Exception.h"
#include "Poco/Dynamic/Var.h"
#include "Poco/Dynamic/VarHolder.h"
#include "Poco/Bugcheck.h"
#include "Poco/Dynamic/Struct.h"
#include "Poco/Dynamic/Pair.h"
#include "Poco/Dynamic/VarVisitor.h"
#include "Poco/Dynamic/VarIterator.h"
#include "Poco/Thread.h"
#include "Poco/UUID.h"
#include "Poco/DateTime.h"
#include "Poco/LocalDateTime.h"
#include "Poco/Timestamp.h"
#include "Poco/Types.h"
#include "Poco/NumberFormatter.h"
#include "Poco/Format.h"
#include "Poco/UTFString.h"
#include "Poco/UnicodeConverter.h"
#include "Poco/ValueTypeId.h"
#include <map>
#include <list>
#include <deque>
#include <cstddef>
#include <utility>
#include <type_traits>
#include <iostream>
#include <atomic>
#include <memory>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <cmath>
#include <compare>
#include <algorithm>
#include <concepts>
#include <functional>
#include <iterator>
#include <limits>
#include <ranges>
#include <string>
#include <string_view>
#include <thread>
#include <typeinfo>
#include <vector>


using namespace Poco;
using namespace Poco::Dynamic;


namespace {


std::string messageOf(const Poco::Exception& exc)
	/// Returns the message of exc without the stack trace that a build with ENABLE_TRACE appends.
{
	const std::string& message = exc.message();
	return message.substr(0, message.find('\n'));
}


class ConvertsToVar
{
public:
	operator Var () const
	{
		return Var(7);
	}
};


struct ForeignNumber
	/// A number whose holder has a type id outside the range of Foundation,
	/// as a numeric holder of another library would have.
{
	Poco::Int64 value;
};


struct LegacyValue
	/// A trivially copyable value whose holder keeps the default moveTo()
	/// and has a constructor that throws while *pThrowing is true.
{
	const bool* pThrowing;
};


class ConvertsToString
	/// A name that converts only to std::string.
{
public:
	explicit ConvertsToString(std::string name): _name(std::move(name))
	{
	}

	operator std::string () const
	{
		return _name;
	}

private:
	std::string _name;
};


class CountingIntHolder: public VarHolderImpl<int>
	/// An int holder whose destructor counts how often it runs.
{
public:
	CountingIntHolder() = delete;

	explicit CountingIntHolder(int value): VarHolderImpl<int>(value)
	{
	}

	CountingIntHolder(const CountingIntHolder&) = delete;
	CountingIntHolder(CountingIntHolder&&) = delete;
	CountingIntHolder& operator = (const CountingIntHolder&) = delete;
	CountingIntHolder& operator = (CountingIntHolder&&) = delete;

	~CountingIntHolder() override
	{
		++_destroyed;
	}

	[[nodiscard]] static int destroyed()
	{
		return _destroyed;
	}

	static void resetDestroyed()
	{
		_destroyed = 0;
	}

private:
	static inline int _destroyed = 0;
};


template <std::size_t S>
class InstanceCounter
	/// A value of S bytes that counts the live values of its type.
{
public:
	InstanceCounter() noexcept
	{
		++_instances;
	}

	InstanceCounter(const InstanceCounter& other) noexcept: _data(other._data)
	{
		++_instances;
	}

	InstanceCounter(InstanceCounter&& other) noexcept: _data(other._data)
	{
		++_instances;
	}

	InstanceCounter& operator = (const InstanceCounter&) = delete;
	InstanceCounter& operator = (InstanceCounter&&) = delete;

	~InstanceCounter()
	{
		--_instances;
	}

	[[nodiscard]] static int instances()
	{
		return _instances;
	}

private:
	std::array<char, S> _data{};
	static inline int _instances = 0;
};


template <typename List, std::size_t... I>
bool hasTypeIdOneAboveIndex(std::index_sequence<I...>)
	/// Returns true if the holder of the I-th type of List has the type id I + 1,
	/// which also shows that List contains no type twice.
{
	return ((Placeholder<VarHolder>::holderTypeId<VarHolderImpl<typename Poco::TypeGetter<I, List>::HeadType>,
		typename Poco::TypeGetter<I, List>::HeadType>() == I + 1) && ...);
}


class Dummy
{
public:
	Dummy(): _val(0)
	{
	}

	Dummy(int val): _val(val)
	{
	}

	operator int () const
	{
		return _val;
	}

	bool operator == (int i) const
	{
		return i == _val;
	}

	friend bool operator == (const Dummy &d1, const Dummy &d2)
	{
		return d1._val == d2._val;
	}

private:
	int _val;
};


class ExtendedStruct: public DynamicStruct
	/// A DynamicStruct with an additional member. Its holder is derived
	/// from the DynamicStruct holder.
{
public:
	ExtendedStruct() = default;

	ExtendedStruct(const ExtendedStruct& other) = default;
	ExtendedStruct(ExtendedStruct&& other) noexcept(std::is_nothrow_move_constructible_v<DynamicStruct>) = default;

	~ExtendedStruct() override = default;

	ExtendedStruct& operator = (const ExtendedStruct& other) = default;
	ExtendedStruct& operator = (ExtendedStruct&& other) noexcept(std::is_nothrow_move_assignable_v<DynamicStruct>) = default;

	[[nodiscard]] int extra() const
	{
		return _extra;
	}

private:
	int _extra = 42;
};


struct ExactInteger
	/// An integer as sign and magnitude, which holds the limits of all integer types.
{
	bool negative = false;
	Poco::UInt64 magnitude = 0;
};


template <typename T>
[[nodiscard]] bool holdsExactly(const ExactInteger& value)
	/// Returns true if T represents value exactly; char as an unsigned byte.
{
	if constexpr (std::is_same_v<T, char>)
		return holdsExactly<unsigned char>(value);
	else if constexpr (std::is_floating_point_v<T>)
		return value.magnitude == 0 ||
			static_cast<int>(std::bit_width(value.magnitude >> std::countr_zero(value.magnitude))) <= std::numeric_limits<T>::digits;
	else if (value.negative)
		return std::is_signed_v<T> && value.magnitude - 1 <= static_cast<Poco::UInt64>(std::numeric_limits<T>::max());
	else
		return value.magnitude <= static_cast<Poco::UInt64>(std::numeric_limits<T>::max());
}


template <typename T>
[[nodiscard]] T valueOf(const ExactInteger& value)
	/// Returns value as a T, which must hold it exactly.
{
	if constexpr (std::is_same_v<T, char>)
		return static_cast<char>(static_cast<unsigned char>(value.magnitude));
	else if constexpr (std::is_floating_point_v<T>)
		return value.negative ? -static_cast<T>(value.magnitude) : static_cast<T>(value.magnitude);
	else if (value.negative)
		return static_cast<T>(-static_cast<T>(value.magnitude - 1) - 1);
	else
		return static_cast<T>(value.magnitude);
}


template <typename T>
void addLimitsOf(std::vector<ExactInteger>& values)
	/// Adds the lowest and the highest value of the integer type T and their neighbours.
{
	const Poco::UInt64 max = static_cast<Poco::UInt64>(std::numeric_limits<T>::max());
	values.push_back({false, max});
	values.push_back({false, max - 1});
	if (max < std::numeric_limits<Poco::UInt64>::max()) values.push_back({false, max + 1});
	if constexpr (std::is_signed_v<T>)
	{
		values.push_back({true, max + 1});
		values.push_back({true, max});
		values.push_back({true, max + 2});
	}
}


[[nodiscard]] std::vector<ExactInteger> integerBoundaries()
	/// The integers at which a conversion between arithmetic types can change from a value to a RangeException.
{
	std::vector<ExactInteger> values{{false, 0}, {false, 1}, {true, 1}, {false, 2}, {true, 2},
		{false, (Poco::UInt64{1} << 24) + 1}, {false, (Poco::UInt64{1} << 53) + 1}, {true, (Poco::UInt64{1} << 53) + 1}};
	addLimitsOf<signed char>(values);
	addLimitsOf<unsigned char>(values);
	addLimitsOf<short>(values);
	addLimitsOf<unsigned short>(values);
	addLimitsOf<int>(values);
	addLimitsOf<unsigned>(values);
	addLimitsOf<long>(values);
	addLimitsOf<unsigned long>(values);
	addLimitsOf<long long>(values);
	addLimitsOf<unsigned long long>(values);
	return values;
}


template <typename F, typename S>
void addFloatingLimitsOf(std::vector<S>& values)
	/// Adds the highest and lowest finite value of the floating-point type F,
	/// and the next values of S beyond them, if S holds them.
{
	if constexpr (std::numeric_limits<F>::max_exponent <= std::numeric_limits<S>::max_exponent)
	{
		const S max = std::numeric_limits<F>::max();
		values.push_back(max);
		values.push_back(-max);
		if (max < std::numeric_limits<S>::max())
		{
			values.push_back(std::nextafter(max, std::numeric_limits<S>::infinity()));
			values.push_back(-std::nextafter(max, std::numeric_limits<S>::infinity()));
		}
	}
}


template <typename S>
[[nodiscard]] std::vector<S> boundariesOf()
	/// The values of S at which a conversion to another arithmetic type can
	/// change from a value to a RangeException.
{
	std::vector<S> values;
	if constexpr (std::is_same_v<S, bool>)
	{
		values = {false, true};
	}
	else
	{
		for (const auto& value: integerBoundaries())
		{
			if (holdsExactly<S>(value)) values.push_back(valueOf<S>(value));
		}
	}
	if constexpr (std::is_floating_point_v<S>)
	{
		values.insert(values.end(), {S{0.5}, S{-0.5}, S{255.5}, S{-128.5},
			std::numeric_limits<S>::denorm_min(), std::numeric_limits<S>::infinity(),
			-std::numeric_limits<S>::infinity(), std::numeric_limits<S>::quiet_NaN()});
		addFloatingLimitsOf<float>(values);
		addFloatingLimitsOf<double>(values);
		addFloatingLimitsOf<long double>(values);
	}
	return values;
}


template <typename T, typename S>
[[nodiscard]] bool converts(S value)
	/// Returns true if the conversion rule of Var gives a T for value, false if it gives a RangeException.
{
	using Target = std::conditional_t<std::is_same_v<T, char>, unsigned char, T>;
	if constexpr (std::is_same_v<T, bool> || std::is_same_v<S, bool>)
	{
		return true;
	}
	else if constexpr (std::is_same_v<S, char>)
	{
		return converts<T>(static_cast<unsigned char>(value));
	}
	else if constexpr (std::is_integral_v<S>)
	{
		const bool negative = std::cmp_less(value, 0);
		const Poco::UInt64 magnitude = negative ? Poco::UInt64{0} - static_cast<Poco::UInt64>(value) : static_cast<Poco::UInt64>(value);
		return holdsExactly<Target>(ExactInteger{.negative = negative, .magnitude = magnitude});
	}
	else if constexpr (std::is_floating_point_v<Target>)
	{
		return !std::isfinite(value) || std::fabs(static_cast<long double>(value)) <= static_cast<long double>(std::numeric_limits<Target>::max());
	}
	else
	{
		const long double limit = std::ldexp(1.0L, std::numeric_limits<Target>::digits);
		const long double lowest = std::is_signed_v<Target> ? -limit : 0.0L;
		const long double truncated = std::trunc(static_cast<long double>(value));
		return truncated >= lowest && truncated < limit;
	}
}


template <typename T, typename S>
[[nodiscard]] T convertedValue(S value)
	/// Returns value converted to T as Var converts it, for a value that converts.
{
	if constexpr (std::is_same_v<S, char>)
		return convertedValue<T>(static_cast<unsigned char>(value));
	else if constexpr (std::is_same_v<T, char>)
		return static_cast<char>(static_cast<unsigned char>(value));
	else
		return static_cast<T>(value);
}


template <typename T, typename S>
void checkConversionsTo(const std::vector<S>& values, std::vector<std::string>& errors)
	/// Converts each value to T and adds a description of each result
	/// that differs from converts() and convertedValue() to errors.
{
	for (const S value: values)
	{
		const std::string what = Poco::demangle<S>() + " " + std::to_string(value) + " to " + Poco::demangle<T>();
		try
		{
			const T result = Var(value).convert<T>();
			const T expected = convertedValue<T>(value);
			bool same = (result == expected);
			if constexpr (std::is_floating_point_v<T>)
				same = same || (std::isnan(result) && std::isnan(expected));
			if (!converts<T>(value)) errors.push_back(what + ": no RangeException");
			else if (!same) errors.push_back(what + ": wrong value");
		}
		catch (const Poco::RangeException&)
		{
			if (converts<T>(value)) errors.push_back(what + ": RangeException");
		}
		catch (const Poco::Exception& exc)
		{
			errors.push_back(what + ": " + exc.displayText());
		}
	}
}


template <typename S>
void checkConversionsFrom(std::vector<std::string>& errors)
	/// Converts the boundary values of S to every type that Var converts numbers to.
{
	const std::vector<S> values = boundariesOf<S>();
	checkConversionsTo<Poco::Int8>(values, errors);
	checkConversionsTo<Poco::Int16>(values, errors);
	checkConversionsTo<Poco::Int32>(values, errors);
	checkConversionsTo<Poco::Int64>(values, errors);
	checkConversionsTo<Poco::UInt8>(values, errors);
	checkConversionsTo<Poco::UInt16>(values, errors);
	checkConversionsTo<Poco::UInt32>(values, errors);
	checkConversionsTo<Poco::UInt64>(values, errors);
	checkConversionsTo<long>(values, errors);
	checkConversionsTo<unsigned long>(values, errors);
	checkConversionsTo<long long>(values, errors);
	checkConversionsTo<unsigned long long>(values, errors);
	checkConversionsTo<float>(values, errors);
	checkConversionsTo<double>(values, errors);
	checkConversionsTo<char>(values, errors);
	checkConversionsTo<bool>(values, errors);
}


enum class Number: int
{
	MINUS_ONE = -1,
	SMALL = 32,
	BIG = 300,
	INEXACT_IN_FLOAT = 16777217
};


enum class Letter: char
{
	A = 'A',
	HIGH = '\xe9'
};


enum class OperandKind
	/// The kinds of operands in the tables of the operator tests.
{
	EMPTY,
	BOOLEAN,
	SIGNED,
	UNSIGNED,
	FLOATING_POINT,
	LONG_DOUBLE,
	STRING
};


struct Operand
{
	Var value;
	OperandKind kind;
};


[[nodiscard]] std::vector<Operand> operandsOfEveryType(int number)
	/// Returns the single digit number held in each integer type and floating-point type,
	/// as bool (number != 0), as its digit in a char and in a std::string, and an empty Var.
{
	return {
		{Var(), OperandKind::EMPTY},
		{Var(number != 0), OperandKind::BOOLEAN},
		{Var(static_cast<Poco::Int8>(number)), OperandKind::SIGNED},
		{Var(static_cast<Poco::Int16>(number)), OperandKind::SIGNED},
		{Var(static_cast<Poco::Int32>(number)), OperandKind::SIGNED},
		{Var(static_cast<Poco::Int64>(number)), OperandKind::SIGNED},
		{Var(static_cast<long>(number)), OperandKind::SIGNED},
		{Var(static_cast<long long>(number)), OperandKind::SIGNED},
		{Var(static_cast<char>('0' + number)), OperandKind::STRING},
		{Var(static_cast<Poco::UInt8>(number)), OperandKind::UNSIGNED},
		{Var(static_cast<Poco::UInt16>(number)), OperandKind::UNSIGNED},
		{Var(static_cast<Poco::UInt32>(number)), OperandKind::UNSIGNED},
		{Var(static_cast<Poco::UInt64>(number)), OperandKind::UNSIGNED},
		{Var(static_cast<unsigned long>(number)), OperandKind::UNSIGNED},
		{Var(static_cast<unsigned long long>(number)), OperandKind::UNSIGNED},
		{Var(static_cast<float>(number)), OperandKind::FLOATING_POINT},
		{Var(static_cast<double>(number)), OperandKind::FLOATING_POINT},
		{Var(static_cast<long double>(number)), OperandKind::LONG_DOUBLE},
		{Var(std::to_string(number)), OperandKind::STRING}
	};
}


[[nodiscard]] bool isNumber(OperandKind kind)
{
	return kind != OperandKind::EMPTY && kind != OperandKind::BOOLEAN && kind != OperandKind::STRING;
}


[[nodiscard]] int kindPosition(OperandKind kind)
	/// Returns the position of the kind in the order of the comparison operators:
	/// empty, bool, number, string.
{
	switch (kind)
	{
	case OperandKind::EMPTY:
		return 0;
	case OperandKind::BOOLEAN:
		return 1;
	case OperandKind::STRING:
		return 3;
	default:
		return 2;
	}
}


[[nodiscard]] const std::type_info& arithmeticResultType(OperandKind left, OperandKind right)
	/// Returns the type of the result of arithmetic with two numbers.
{
	if (left == OperandKind::LONG_DOUBLE || right == OperandKind::LONG_DOUBLE) return typeid(long double);
	if (left == OperandKind::FLOATING_POINT || right == OperandKind::FLOATING_POINT) return typeid(double);
	if (left == OperandKind::UNSIGNED && right == OperandKind::UNSIGNED) return typeid(Poco::UInt64);
	return typeid(Poco::Int64);
}


[[nodiscard]] std::string describe(const Var& left, const std::string& operation, const Var& right)
{
	const auto name = [](const Var& value) { return value.isEmpty() ? std::string("empty") : value.typeName(); };
	return name(left) + " " + operation + " " + name(right);
}


[[nodiscard]] bool comparesAs(const Var& left, const Var& right, std::partial_ordering expected)
	/// Returns true if every comparison operator gives the result of the expected order.
{
	return (left == right) == std::is_eq(expected) &&
		(left != right) == std::is_neq(expected) &&
		(left < right) == std::is_lt(expected) &&
		(left <= right) == std::is_lteq(expected) &&
		(left > right) == std::is_gt(expected) &&
		(left >= right) == std::is_gteq(expected) &&
		(left <=> right) == expected;
}


[[nodiscard]] std::vector<std::pair<Var, int>> specialNumbersWithRank()
	/// Returns the signed zeros, the infinities and the NaNs of the floating-point types and
	/// some other numbers, each with its rank in the order of Var: equivalent numbers have the
	/// same rank, a smaller number a smaller rank.
{
	constexpr double INF = std::numeric_limits<double>::infinity();
	constexpr double NAN_VALUE = std::numeric_limits<double>::quiet_NaN();
	return {
		{Var(-INF), 0}, {Var(-std::numeric_limits<float>::infinity()), 0}, {Var(-std::numeric_limits<long double>::infinity()), 0},
		{Var(std::numeric_limits<Poco::Int64>::min()), 1},
		{Var(-0.0), 2}, {Var(0.0), 2}, {Var(-0.0f), 2}, {Var(0.0L), 2}, {Var(0), 2}, {Var(Poco::UInt8(0)), 2},
		{Var(6), 3}, {Var(6.0), 3}, {Var(Poco::UInt64(6)), 3},
		{Var(std::numeric_limits<Poco::UInt64>::max()), 4},
		{Var(INF), 5}, {Var(std::numeric_limits<float>::infinity()), 5}, {Var(std::numeric_limits<long double>::infinity()), 5},
		{Var(NAN_VALUE), 6}, {Var(-NAN_VALUE), 6}, {Var(std::numeric_limits<float>::quiet_NaN()), 6},
		{Var(std::numeric_limits<double>::signaling_NaN()), 6}, {Var(std::numeric_limits<long double>::quiet_NaN()), 6}
	};
}


template <typename E, typename F>
[[nodiscard]] bool throws(F function)
	/// Returns true if function throws an E.
{
	try
	{
		function();
	}
	catch (E&)
	{
		return true;
	}
	return false;
}


template <typename T>
concept CompoundAssignableFromVar = requires (T& left, const Var& right) { left += right; };
	/// True if a T is a left operand of += with a Var right operand.


Var visitedValue;
	/// The value that the visitor handlers without captures store.


void visitString(const std::string& value)
{
	visitedValue = value;
}

}


namespace Poco::Dynamic {


template <>
class VarHolderImpl<ExtendedStruct>: public VarHolderImpl<DynamicStruct>
{
public:
	VarHolderImpl() = delete;

	explicit VarHolderImpl(const ExtendedStruct& val):
		VarHolderImpl<DynamicStruct>(static_cast<const DynamicStruct&>(val)),
		_extended(val)
	{
	}

	VarHolderImpl(const VarHolderImpl&) = delete;
	VarHolderImpl(VarHolderImpl&&) = delete;
	VarHolderImpl& operator = (const VarHolderImpl&) = delete;
	VarHolderImpl& operator = (VarHolderImpl&&) = delete;

	~VarHolderImpl() override = default;

	[[nodiscard]] const std::type_info& type() const override
	{
		return typeid(ExtendedStruct);
	}

	[[nodiscard]] VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _extended);
	}

	VarHolder* moveTo(Placeholder<VarHolder>* pVarHolder) noexcept(std::is_nothrow_move_constructible_v<ExtendedStruct>) override
	{
		return moveHolder(pVarHolder, _extended);
	}

	[[nodiscard]] const ExtendedStruct& value() const
	{
		return _extended;
	}

private:
	ExtendedStruct _extended;
};


template <>
class VarHolderImpl<ForeignNumber>: public VarHolder
{
public:
	VarHolderImpl() = delete;

	explicit VarHolderImpl(const ForeignNumber& val) noexcept: _val(val)
	{
	}

	VarHolderImpl(const VarHolderImpl&) = delete;
	VarHolderImpl(VarHolderImpl&&) = delete;
	VarHolderImpl& operator = (const VarHolderImpl&) = delete;
	VarHolderImpl& operator = (VarHolderImpl&&) = delete;

	~VarHolderImpl() override = default;

	static constexpr unsigned char TYPE_ID = Poco::Impl::RESERVED_TYPE_ID_BASE + 1;
	using TypeIdHolder = VarHolderImpl;

	[[nodiscard]] const std::type_info& type() const override
	{
		return typeid(ForeignNumber);
	}

	[[nodiscard]] VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _val);
	}

	void convert(Int64& val) const override
	{
		val = _val.value;
	}

	[[nodiscard]] bool isInteger() const override
	{
		return true;
	}

	[[nodiscard]] bool isSigned() const override
	{
		return true;
	}

	[[nodiscard]] bool isNumeric() const override
	{
		return true;
	}

	[[nodiscard]] const ForeignNumber& value() const
	{
		return _val;
	}

private:
	ForeignNumber _val;
};


template <>
class VarHolderImpl<LegacyValue>: public VarHolder
	/// A holder written as for POCO 1.x: it keeps the default moveTo(),
	/// and its constructor can throw.
{
public:
	VarHolderImpl() = delete;

	explicit VarHolderImpl(const LegacyValue& val): _val(val), _name("legacy")
	{
		if (*val.pThrowing) throw RuntimeException("holder construction failed");
	}

	VarHolderImpl(const VarHolderImpl&) = delete;
	VarHolderImpl(VarHolderImpl&&) = delete;
	VarHolderImpl& operator = (const VarHolderImpl&) = delete;
	VarHolderImpl& operator = (VarHolderImpl&&) = delete;

	~VarHolderImpl() override = default;

	[[nodiscard]] const std::type_info& type() const override
	{
		return typeid(LegacyValue);
	}

	[[nodiscard]] VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _val);
	}

	void convert(std::string& val) const override
	{
		val = _name;
	}

	[[nodiscard]] const LegacyValue& value() const
	{
		return _val;
	}

private:
	LegacyValue _val;
	std::string _name;
};


} // namespace Poco::Dynamic


VarTest::VarTest(const std::string& rName): CppUnit::TestCase(rName)
{
}


VarTest::~VarTest()
{
}


void VarTest::testInt8()
{
	Poco::Int8 src = 32;
	Var a1 = src;

	assertTrue (a1.type() == typeid(Poco::Int8));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 32);
	assertTrue (s15 == 32);
	assertTrue (s16 == 32);
	assertTrue (s17 == 32);
	assertTrue (s1 == "32");
	assertTrue (s2 == 32);
	assertTrue (s3 == 32);
	assertTrue (s4 == 32);
	assertTrue (s5 == 32);
	assertTrue (s6 == 32);
	assertTrue (s7 == 32);
	assertTrue (s8 == 32);
	assertTrue (s9 == 32);
	assertTrue (s10 == 32.0F);
	assertTrue (s11 == 32.0);
	assertTrue (s12);
	assertTrue (s13 == ' ');
	Var a2(a1);
	std::string t2;
	a2.convert(t2);
	assertTrue (s1 == t2);

	Int8 value = a1.extract<Int8>();
	assertTrue (value == 32);

	try
	{
		(void) a1.extract<Int16>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}

	Var a3 = a1 + 1;
	assertTrue (a3 == 33);
	a3 = a1 - 1;
	assertTrue (a3 == 31);
	a3 += 1;
	assertTrue (a3 == 32);
	a3 -= 1;
	assertTrue (a3 == 31);
	a3 = a1 / 2;
	assertTrue (a3 == 16);
	a3 = a1 * 2;
	assertTrue (a3 == 64);
	a3 /= 2;
	assertTrue (a3 == 32);
	a3 *= 2;
	assertTrue (a3 == 64);
}


void VarTest::testInt16()
{
	Poco::Int16 src = 32;
	Var a1 = src;

	assertTrue (a1.type() == typeid(Poco::Int16));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 32);
	assertTrue (s15 == 32);
	assertTrue (s16 == 32);
	assertTrue (s17 == 32);
	assertTrue (s1 == "32");
	assertTrue (s2 == 32);
	assertTrue (s3 == 32);
	assertTrue (s4 == 32);
	assertTrue (s5 == 32);
	assertTrue (s6 == 32);
	assertTrue (s7 == 32);
	assertTrue (s8 == 32);
	assertTrue (s9 == 32);
	assertTrue (s10 == 32.0F);
	assertTrue (s11 == 32.0);
	assertTrue (s12);
	assertTrue (s13 == ' ');
	Var a2(a1);
	std::string t2;
	a2.convert(t2);
	assertTrue (s1 == t2);

	Int16 value = a1.extract<Int16>();
	assertTrue (value == 32);

	try
	{
		(void) a1.extract<Int32>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}

	Var a3 = a1 + 1;
	assertTrue (a3 == 33);
	a3 = a1 - 1;
	assertTrue (a3 == 31);
	a3 += 1;
	assertTrue (a3 == 32);
	a3 -= 1;
	assertTrue (a3 == 31);
	a3 = a1 / 2;
	assertTrue (a3 == 16);
	a3 = a1 * 2;
	assertTrue (a3 == 64);
	a3 /= 2;
	assertTrue (a3 == 32);
	a3 *= 2;
	assertTrue (a3 == 64);
}


void VarTest::testInt32()
{
	Poco::Int32 src = 32;
	Var a1 = src;

	assertTrue (a1.type() == typeid(Poco::Int32));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 32);
	assertTrue (s15 == 32);
	assertTrue (s16 == 32);
	assertTrue (s17 == 32);
	assertTrue (s1 == "32");
	assertTrue (s2 == 32);
	assertTrue (s3 == 32);
	assertTrue (s4 == 32);
	assertTrue (s5 == 32);
	assertTrue (s6 == 32);
	assertTrue (s7 == 32);
	assertTrue (s8 == 32);
	assertTrue (s9 == 32);
	assertTrue (s10 == 32.0F);
	assertTrue (s11 == 32.0);
	assertTrue (s12);
	assertTrue (s13 == ' ');
	Var a2(a1);
	std::string t2;
	a2.convert(t2);
	assertTrue (s1 == t2);

	Int32 value = a1.extract<Int32>();
	assertTrue (value == 32);

	try
	{
		(void) a1.extract<Int16>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}

	Var a3 = a1 + 1;
	assertTrue (a3 == 33);
	a3 = a1 - 1;
	assertTrue (a3 == 31);
	a3 += 1;
	assertTrue (a3 == 32);
	a3 -= 1;
	assertTrue (a3 == 31);
	a3 = a1 / 2;
	assertTrue (a3 == 16);
	a3 = a1 * 2;
	assertTrue (a3 == 64);
	a3 /= 2;
	assertTrue (a3 == 32);
	a3 *= 2;
	assertTrue (a3 == 64);
}


void VarTest::testInt64()
{
	Poco::Int64 src = 32;
	Var a1 = src;

	assertTrue (a1.type() == typeid(Poco::Int64));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 32);
	assertTrue (s15 == 32);
	assertTrue (s16 == 32);
	assertTrue (s17 == 32);
	assertTrue (s1 == "32");
	assertTrue (s2 == 32);
	assertTrue (s3 == 32);
	assertTrue (s4 == 32);
	assertTrue (s5 == 32);
	assertTrue (s6 == 32);
	assertTrue (s7 == 32);
	assertTrue (s8 == 32);
	assertTrue (s9 == 32);
	assertTrue (s10 == 32.0F);
	assertTrue (s11 == 32.0);
	assertTrue (s12);
	assertTrue (s13 == ' ');
	Var a2(a1);
	std::string t2;
	a2.convert(t2);
	assertTrue (s1 == t2);

	Int64 value = a1.extract<Int64>();
	assertTrue (value == 32);

	try
	{
		(void) a1.extract<Int16>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}

	Var a3 = a1 + 1;
	assertTrue (a3 == 33);
	a3 = a1 - 1;
	assertTrue (a3 == 31);
	a3 += 1;
	assertTrue (a3 == 32);
	a3 -= 1;
	assertTrue (a3 == 31);
	a3 = a1 / 2;
	assertTrue (a3 == 16);
	a3 = a1 * 2;
	assertTrue (a3 == 64);
	a3 /= 2;
	assertTrue (a3 == 32);
	a3 *= 2;
	assertTrue (a3 == 64);

	{
		// Convert a negative integer to a double
		const Poco::Int64 srcNegative = -32;
		const Var aNegative = srcNegative;
		const double valueFloat = aNegative.convert<double>();
		assertTrue (valueFloat == -32.0F);
	}
}


void VarTest::testUInt8()
{
	Poco::UInt8 src = 32;
	Var a1 = src;

	assertTrue (a1.type() == typeid(Poco::UInt8));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 32);
	assertTrue (s15 == 32);
	assertTrue (s16 == 32);
	assertTrue (s17 == 32);
	assertTrue (s1 == "32");
	assertTrue (s2 == 32);
	assertTrue (s3 == 32);
	assertTrue (s4 == 32);
	assertTrue (s5 == 32);
	assertTrue (s6 == 32);
	assertTrue (s7 == 32);
	assertTrue (s8 == 32);
	assertTrue (s9 == 32);
	assertTrue (s10 == 32.0F);
	assertTrue (s11 == 32.0);
	assertTrue (s12);
	assertTrue (s13 == ' ');
	Var a2(a1);
	std::string t2;
	a2.convert(t2);
	assertTrue (s1 == t2);

	UInt8 value = a1.extract<UInt8>();
	assertTrue (value == 32);

	try
	{
		(void) a1.extract<Int16>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}

	Var a3 = a1 + 1;
	assertTrue (a3 == 33);
	a3 = a1 - 1;
	assertTrue (a3 == 31);
	a3 += 1;
	assertTrue (a3 == 32);
	a3 -= 1;
	assertTrue (a3 == 31);
	a3 = a1 / 2;
	assertTrue (a3 == 16);
	a3 = a1 * 2;
	assertTrue (a3 == 64);
	a3 /= 2;
	assertTrue (a3 == 32);
	a3 *= 2;
	assertTrue (a3 == 64);
}


void VarTest::testUInt16()
{
	Poco::UInt16 src = 32;
	Var a1 = src;

	assertTrue (a1.type() == typeid(Poco::UInt16));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 32);
	assertTrue (s15 == 32);
	assertTrue (s16 == 32);
	assertTrue (s17 == 32);
	assertTrue (s1 == "32");
	assertTrue (s2 == 32);
	assertTrue (s3 == 32);
	assertTrue (s4 == 32);
	assertTrue (s5 == 32);
	assertTrue (s6 == 32);
	assertTrue (s7 == 32);
	assertTrue (s8 == 32);
	assertTrue (s9 == 32);
	assertTrue (s10 == 32.0F);
	assertTrue (s11 == 32.0);
	assertTrue (s12);
	assertTrue (s13 == ' ');
	Var a2(a1);
	std::string t2;
	a2.convert(t2);
	assertTrue (s1 == t2);

	UInt16 value = a1.extract<UInt16>();
	assertTrue (value == 32);

	try
	{
		(void) a1.extract<Int16>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}

	Var a3 = a1 + 1;
	assertTrue (a3 == 33);
	a3 = a1 - 1;
	assertTrue (a3 == 31);
	a3 += 1;
	assertTrue (a3 == 32);
	a3 -= 1;
	assertTrue (a3 == 31);
	a3 = a1 / 2;
	assertTrue (a3 == 16);
	a3 = a1 * 2;
	assertTrue (a3 == 64);
	a3 /= 2;
	assertTrue (a3 == 32);
	a3 *= 2;
	assertTrue (a3 == 64);
}


void VarTest::testUInt32()
{
	Poco::UInt32 src = 32;
	Var a1 = src;

	assertTrue (a1.type() == typeid(Poco::UInt32));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 32);
	assertTrue (s15 == 32);
	assertTrue (s16 == 32);
	assertTrue (s17 == 32);
	assertTrue (s1 == "32");
	assertTrue (s2 == 32);
	assertTrue (s3 == 32);
	assertTrue (s4 == 32);
	assertTrue (s5 == 32);
	assertTrue (s6 == 32);
	assertTrue (s7 == 32);
	assertTrue (s8 == 32);
	assertTrue (s9 == 32);
	assertTrue (s10 == 32.0F);
	assertTrue (s11 == 32.0);
	assertTrue (s12);
	assertTrue (s13 == ' ');
	Var a2(a1);
	std::string t2;
	a2.convert(t2);
	assertTrue (s1 == t2);

	UInt32 value = a1.extract<UInt32>();
	assertTrue (value == 32);

	try
	{
		(void) a1.extract<Int16>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}

	Var a3 = a1 + 1;
	assertTrue (a3 == 33);
	a3 = a1 - 1;
	assertTrue (a3 == 31);
	a3 += 1;
	assertTrue (a3 == 32);
	a3 -= 1;
	assertTrue (a3 == 31);
	a3 = a1 / 2;
	assertTrue (a3 == 16);
	a3 = a1 * 2;
	assertTrue (a3 == 64);
	a3 /= 2;
	assertTrue (a3 == 32);
	a3 *= 2;
	assertTrue (a3 == 64);
}


void VarTest::testUInt64()
{
	Poco::UInt64 src = 32;
	Var a1 = src;

	assertTrue (a1.type() == typeid(Poco::UInt64));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 32);
	assertTrue (s15 == 32);
	assertTrue (s16 == 32);
	assertTrue (s17 == 32);
	assertTrue (s1 == "32");
	assertTrue (s2 == 32);
	assertTrue (s3 == 32);
	assertTrue (s4 == 32);
	assertTrue (s5 == 32);
	assertTrue (s6 == 32);
	assertTrue (s7 == 32);
	assertTrue (s8 == 32);
	assertTrue (s9 == 32);
	assertTrue (s10 == 32.0F);
	assertTrue (s11 == 32.0);
	assertTrue (s12);
	assertTrue (s13 == ' ');
	Var a2(a1);
	std::string t2;
	a2.convert(t2);
	assertTrue (s1 == t2);

	UInt64 value = a1.extract<UInt64>();
	assertTrue (value == 32);

	try
	{
		(void) a1.extract<Int16>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}

	Var a3 = a1 + 1;
	assertTrue (a3 == 33);
	a3 = a1 - 1;
	assertTrue (a3 == 31);
	a3 += 1;
	assertTrue (a3 == 32);
	a3 -= 1;
	assertTrue (a3 == 31);
	a3 = a1 / 2;
	assertTrue (a3 == 16);
	a3 = a1 * 2;
	assertTrue (a3 == 64);
	a3 /= 2;
	assertTrue (a3 == 32);
	a3 *= 2;
	assertTrue (a3 == 64);
}


void VarTest::testBool()
{
	bool src = true;
	Var a1 = src;

	assertTrue (a1.type() == typeid(bool));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 1);
	assertTrue (s15 == 1);
	assertTrue (s16 == 1);
	assertTrue (s17 == 1);
	assertTrue (s1 == "true");
	assertTrue (s2 == 1);
	assertTrue (s3 == 1);
	assertTrue (s4 == 1);
	assertTrue (s5 == 1);
	assertTrue (s6 == 1);
	assertTrue (s7 == 1);
	assertTrue (s8 == 1);
	assertTrue (s9 == 1);
	assertTrue (s10 == 1.0f);
	assertTrue (s11 == 1.0);
	assertTrue (s12);
	assertTrue (s13 == '\x1');
	Var a2(a1);
	std::string t2;
	a2.convert(t2);
	assertTrue (s1 == t2);

	bool value = a1.extract<bool>();
	assertTrue (value);

	try
	{
		(void) a1.extract<Int16>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}
}


void VarTest::testChar()
{
	char src = ' ';
	Var a1 = src;

	assertTrue (a1.type() == typeid(char));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 32);
	assertTrue (s15 == 32);
	assertTrue (s16 == 32);
	assertTrue (s17 == 32);
	assertTrue (s1 == " ");
	assertTrue (s2 == 32);
	assertTrue (s3 == 32);
	assertTrue (s4 == 32);
	assertTrue (s5 == 32);
	assertTrue (s6 == 32);
	assertTrue (s7 == 32);
	assertTrue (s8 == 32);
	assertTrue (s9 == 32);
	assertTrue (s10 == 32.0F);
	assertTrue (s11 == 32.0);
	assertTrue (s12);
	assertTrue (s13 == ' ');
	Var a2(a1);
	std::string t2;
	a2.convert(t2);
	assertTrue (s1 == t2);

	char value = a1.extract<char>();
	assertTrue (value == ' ');

	try
	{
		(void) a1.extract<Int16>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}
}


void VarTest::testFloat()
{
	Var any("0");
	(void) static_cast<float>(any);

	float src = 32.0F;
	Var a1 = src;

	assertTrue (a1.type() == typeid(float));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 32);
	assertTrue (s15 == 32);
	assertTrue (s16 == 32);
	assertTrue (s17 == 32);
	assertTrue (s1 == "32");
	assertTrue (s2 == 32);
	assertTrue (s3 == 32);
	assertTrue (s4 == 32);
	assertTrue (s5 == 32);
	assertTrue (s6 == 32);
	assertTrue (s7 == 32);
	assertTrue (s8 == 32);
	assertTrue (s9 == 32);
	assertTrue (s10 == 32.0F);
	assertTrue (s11 == 32.0);
	assertTrue (s12);
	assertTrue (s13 == ' ');
	Var a2(a1);
	std::string t2;
	a2.convert(t2);
	assertTrue (s1 == t2);

	float value = a1.extract<float>();
	assertTrue (value == 32.0F);

	try
	{
		(void) a1.extract<Int16>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}

	Var a3 = a1 + 1.0f;
	assertTrue (a3 == 33.0f);
	a3 = a1 - 1.0f;
	assertTrue (a3 == 31.0f);
	a3 += 1.0f;
	assertTrue (a3 == 32.0F);
	a3 -= 1.0f;
	assertTrue (a3 == 31.0f);
	a3 = a1 / 2.0f;
	assertTrue (a3 == 16.0f);
	a3 = a1 * 2.0f;
	assertTrue (a3 == 64.0f);
	a3 /= 2.0f;
	assertTrue (a3 == 32.0F);
	a3 *= 2.0f;
	assertTrue (a3 == 64.0f);
}


void VarTest::testDouble()
{
	double d = 0;
	Var v(d);
	(void) static_cast<float>(v);

	double src = 32.0;
	Var a1 = src;

	assertTrue (a1.type() == typeid(double));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 32);
	assertTrue (s15 == 32);
	assertTrue (s16 == 32);
	assertTrue (s17 == 32);
	assertTrue (s1 == "32");
	assertTrue (s2 == 32);
	assertTrue (s3 == 32);
	assertTrue (s4 == 32);
	assertTrue (s5 == 32);
	assertTrue (s6 == 32);
	assertTrue (s7 == 32);
	assertTrue (s8 == 32);
	assertTrue (s9 == 32);
	assertTrue (s10 == 32.0F);
	assertTrue (s11 == 32.0);
	assertTrue (s12);
	assertTrue (s13 == ' ');
	Var a2(a1);
	std::string t2;
	a2.convert(t2);
	assertTrue (s1 == t2);

	double value = a1.extract<double>();
	assertTrue (value == 32.0);

	try
	{
		(void) a1.extract<Int16>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}


	Var a3 = a1 + 1.0;
	assertTrue (a3 == 33.0);
	a3 = a1 - 1.0;
	assertTrue (a3 == 31.0);
	a3 += 1.0;
	assertTrue (a3 == 32.0);
	a3 -= 1.0;
	assertTrue (a3 == 31.0);
	a3 = a1 / 2.0;
	assertTrue (a3 == 16.0);
	a3 = a1 * 2.0;
	assertTrue (a3 == 64.0);
	a3 /= 2.0;
	assertTrue (a3 == 32.0);
	a3 *= 2.0;
	assertTrue (a3 == 64.0);
}


void VarTest::testString()
{
	Var a1("32");

	assertTrue (a1.type() == typeid(std::string));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12 = false;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 32);
	assertTrue (s15 == 32);
	assertTrue (s16 == 32);
	assertTrue (s17 == 32);
	assertTrue (s1 == "32");
	assertTrue (s2 == 32);
	assertTrue (s3 == 32);
	assertTrue (s4 == 32);
	assertTrue (s5 == 32);
	assertTrue (s6 == 32);
	assertTrue (s7 == 32);
	assertTrue (s8 == 32);
	assertTrue (s9 == 32);
	assertTrue (s10 == 32.0F);
	assertTrue (s11 == 32.0);
	assertTrue (s12);
	assertTrue (s13 == '3');

	const std::string& value = a1.extract<std::string>();
	assertTrue (value == "32");

	try
	{
		(void) a1.extract<Int16>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}

	Var a4(123);
	std::string s("456");
	try { (void) (a4 + s); fail ("must fail"); }
	catch (InvalidArgumentException&) {}
	a4 = "123";
	Var a5 = a4 + s;
	assertTrue (a5 == "123456");
	a4 += s;
	assertTrue (a4 == "123456");
	Var a6 = a4 + "789";
	assertTrue (a6 == "123456789");
	a4 += "789";
	assertTrue (a4 == "123456789");

	a4 = "";
	assertTrue (!a4);
	a4 = "0";
	assertTrue (!a4);
	a4 = "FaLsE";
	assertTrue (!a4);
}


void VarTest::testLong()
{
	long src = 32;
	Var a1 = src;

	assertTrue (a1.type() == typeid(long));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 32);
	assertTrue (s15 == 32);
	assertTrue (s16 == 32);
	assertTrue (s17 == 32);
	assertTrue (s1 == "32");
	assertTrue (s2 == 32);
	assertTrue (s3 == 32);
	assertTrue (s4 == 32);
	assertTrue (s5 == 32);
	assertTrue (s6 == 32);
	assertTrue (s7 == 32);
	assertTrue (s8 == 32);
	assertTrue (s9 == 32);
	assertTrue (s10 == 32.0F);
	assertTrue (s11 == 32.0);
	assertTrue (s12);
	assertTrue (s13 == ' ');
	Var a2(a1);
	std::string t2;
	a2.convert(t2);
	assertTrue (s1 == t2);

	long value = a1.extract<long>();
	assertTrue (value == 32);

	try
	{
		(void) a1.extract<Int16>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}

	Var a3 = a1 + 1;
	assertTrue (a3 == 33);
	a3 = a1 - 1;
	assertTrue (a3 == 31);
	a3 += 1;
	assertTrue (a3 == 32);
	a3 -= 1;
	assertTrue (a3 == 31);
	a3 = a1 / 2;
	assertTrue (a3 == 16);
	a3 = a1 * 2;
	assertTrue (a3 == 64);
	a3 /= 2;
	assertTrue (a3 == 32);
	a3 *= 2;
	assertTrue (a3 == 64);
}


void VarTest::testULong()
{
	unsigned long src = 32;
	Var a1 = src;

	assertTrue (a1.type() == typeid(unsigned long));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 32);
	assertTrue (s15 == 32);
	assertTrue (s16 == 32);
	assertTrue (s17 == 32);
	assertTrue (s1 == "32");
	assertTrue (s2 == 32);
	assertTrue (s3 == 32);
	assertTrue (s4 == 32);
	assertTrue (s5 == 32);
	assertTrue (s6 == 32);
	assertTrue (s7 == 32);
	assertTrue (s8 == 32);
	assertTrue (s9 == 32);
	assertTrue (s10 == 32.0F);
	assertTrue (s11 == 32.0);
	assertTrue (s12);
	assertTrue (s13 == ' ');
	Var a2(a1);
	std::string t2;
	a2.convert(t2);
	assertTrue (s1 == t2);

	unsigned long value = a1.extract<unsigned long>();
	assertTrue (value == 32);

	try
	{
		(void) a1.extract<Int16>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}

	Var a3 = a1 + 1;
	assertTrue (a3 == 33);
	a3 = a1 - 1;
	assertTrue (a3 == 31);
	a3 += 1;
	assertTrue (a3 == 32);
	a3 -= 1;
	assertTrue (a3 == 31);
	a3 = a1 / 2;
	assertTrue (a3 == 16);
	a3 = a1 * 2;
	assertTrue (a3 == 64);
	a3 /= 2;
	assertTrue (a3 == 32);
	a3 *= 2;
	assertTrue (a3 == 64);
}

void VarTest::testLongLong()
{
	long long src = 32;
	Var a1 = src;

	assertTrue (a1.type() == typeid(long long));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 32);
	assertTrue (s15 == 32);
	assertTrue (s16 == 32);
	assertTrue (s17 == 32);
	assertTrue (s1 == "32");
	assertTrue (s2 == 32);
	assertTrue (s3 == 32);
	assertTrue (s4 == 32);
	assertTrue (s5 == 32);
	assertTrue (s6 == 32);
	assertTrue (s7 == 32);
	assertTrue (s8 == 32);
	assertTrue (s9 == 32);
	assertTrue (s10 == 32.0F);
	assertTrue (s11 == 32.0);
	assertTrue (s12);
	assertTrue (s13 == ' ');
	Var a2(a1);
	std::string t2;
	a2.convert(t2);
	assertTrue (s1 == t2);

	long long value = a1.extract<long long>();
	assertTrue (value == 32);

	try
	{
		(void) a1.extract<Int16>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}

	Var a3 = a1 + 1;
	assertTrue (a3 == 33);
	a3 = a1 - 1;
	assertTrue (a3 == 31);
	a3 += 1;
	assertTrue (a3 == 32);
	a3 -= 1;
	assertTrue (a3 == 31);
	a3 = a1 / 2;
	assertTrue (a3 == 16);
	a3 = a1 * 2;
	assertTrue (a3 == 64);
	a3 /= 2;
	assertTrue (a3 == 32);
	a3 *= 2;
	assertTrue (a3 == 64);
}


void VarTest::testULongLong()
{
	unsigned long long src = 32;
	Var a1 = src;

	assertTrue (a1.type() == typeid(unsigned long long));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 32);
	assertTrue (s15 == 32);
	assertTrue (s16 == 32);
	assertTrue (s17 == 32);
	assertTrue (s1 == "32");
	assertTrue (s2 == 32);
	assertTrue (s3 == 32);
	assertTrue (s4 == 32);
	assertTrue (s5 == 32);
	assertTrue (s6 == 32);
	assertTrue (s7 == 32);
	assertTrue (s8 == 32);
	assertTrue (s9 == 32);
	assertTrue (s10 == 32.0F);
	assertTrue (s11 == 32.0);
	assertTrue (s12);
	assertTrue (s13 == ' ');
	Var a2(a1);
	std::string t2;
	a2.convert(t2);
	assertTrue (s1 == t2);

	unsigned long long value = a1.extract<unsigned long long>();
	assertTrue (value == 32);

	try
	{
		(void) a1.extract<Int16>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}

	Var a3 = a1 + 1;
	assertTrue (a3 == 33);
	a3 = a1 - 1;
	assertTrue (a3 == 31);
	a3 += 1;
	assertTrue (a3 == 32);
	a3 -= 1;
	assertTrue (a3 == 31);
	a3 = a1 / 2;
	assertTrue (a3 == 16);
	a3 = a1 * 2;
	assertTrue (a3 == 64);
	a3 /= 2;
	assertTrue (a3 == 32);
	a3 *= 2;
	assertTrue (a3 == 64);
}


void VarTest::testEnumType()
{
	enum class src {
		value = 32
	};

	Var a1 = src::value;

	assertTrue (a1.type() == typeid(src));

	std::string s1;
	Poco::Int8 s2;
	Poco::Int16 s3;
	Poco::Int32 s4;
	Poco::Int64 s5;
	Poco::UInt8 s6;
	Poco::UInt16 s7;
	Poco::UInt32 s8;
	Poco::UInt64 s9;
	float s10;
	double s11;
	bool s12;
	char s13;
	a1.convert(s1);
	a1.convert(s2);
	a1.convert(s3);
	a1.convert(s4);
	a1.convert(s5);
	a1.convert(s6);
	a1.convert(s7);
	a1.convert(s8);
	a1.convert(s9);
	a1.convert(s10);
	a1.convert(s11);
	a1.convert(s12);
	a1.convert(s13);
	long s14;
	unsigned long s15;
	long long s16;
	unsigned long long s17;
	a1.convert(s14);
	a1.convert(s15);
	a1.convert(s16);
	a1.convert(s17);
	assertTrue (s14 == 32);
	assertTrue (s15 == 32);
	assertTrue (s16 == 32);
	assertTrue (s17 == 32);
	assertTrue (s1 == "32");
	assertTrue (s2 == 32);
	assertTrue (s3 == 32);
	assertTrue (s4 == 32);
	assertTrue (s5 == 32);
	assertTrue (s6 == 32);
	assertTrue (s7 == 32);
	assertTrue (s8 == 32);
	assertTrue (s9 == 32);
	assertTrue (s10 == 32.0F);
	assertTrue (s11 == 32.0);
	assertTrue (s12);
	assertTrue (s13 == ' ');
	Var a2(a1);
	std::string t2;
	a2.convert(t2);
	assertTrue (s1 == t2);

	src value = a1.extract<src>();
	assertTrue (value == src::value);

	try
	{
		(void) a1.extract<Int16>();
		fail("bad cast - must throw");
	}
	catch (Poco::BadCastException&)
	{
	}

	Var a3 = a1 + 1;
	assertTrue (a3 == 33);
	a3 = a1 - 1;
	assertTrue (a3 == 31);
	a3 += 1;
	assertTrue (a3 == 32);
	a3 -= 1;
	assertTrue (a3 == 31);
	a3 = a1 / 2;
	assertTrue (a3 == 16);
	a3 = a1 * 2;
	assertTrue (a3 == 64);
	a3 /= 2;
	assertTrue (a3 == 32);
	a3 *= 2;
	assertTrue (a3 == 64);

	enum class charSrc: char {
		value = 'A'
	};

	Var c1 = charSrc::value;
	assertTrue (c1.convert<Int8>() == 65);
	assertTrue (c1.convert<UInt8>() == 65);
	assertTrue (c1.convert<Int64>() == 65);
	assertTrue (c1.convert<UInt64>() == 65);
}


void VarTest::testUDT()
{
	Dummy d0;
	assertTrue (d0 == 0);

	Dummy d(1);
	Var da = d;
	assertTrue (da.extract<Dummy>() == 1);

	Dummy d1 = d;
	Var da1 = d1;
	assertTrue (da1.extract<Dummy>() == 1);

	try
	{
		(void) static_cast<float>(da1);
		fail ("must fail");
	}
	catch (BadCastException&) { }
}


void VarTest::testConversionOperator()
{
	Var any("42");
	int i = any;
	assertTrue (i == 42);
	assertFalse (any == i);

	any = 123;
	std::string s1 = any.convert<std::string>();
	assertTrue (s1 == "123");
	assertFalse (s1 == any);
	assertFalse (any == s1);
	assertFalse ("123" == any);

	any = 321;
	s1 = any.convert<std::string>();
	assertTrue (s1 == "321");

	any = "456";
	assertTrue (any == "456");
	assertTrue ("456" == any);

	any = 789;
	std::string s2 = any.convert<std::string>();
	assertTrue (s2 == "789");
	assertFalse (s2 == any);
	assertFalse (any == s2);
	assertFalse ("789" == any);

	Var any2 = "1.5";
	double d = any2;
	assertTrue (d == 1.5);
	assertFalse (any2 == d);
}


void VarTest::testComparisonOperators()
{
	Var any1 = 1;
	Var any2 = "1";
	assertFalse (any1 == any2);
	assertTrue (any1 == 1);
	assertTrue (1 == any1);
	assertFalse (any1 == "1");
	assertFalse ("1" == any1);
	assertTrue (any1 <= 1);
	assertTrue (1 >= any1);
	assertTrue (any1 <= 2);
	assertTrue (2 >= any1);
	assertTrue (any1 < 2);
	assertTrue (2 > any1);
	assertTrue (any1 > 0);
	assertTrue (0 < any1);
	assertTrue (any1 >= 1);
	assertTrue (1 <= any1);
	assertTrue (any1 >= 0);
	assertTrue (0 <= any1);

	any1 = 1L;
	assertFalse (any1 == any2);
	assertTrue (any1 == 1L);
	assertTrue (1L == any1);
	assertFalse (any1 == "1");
	assertFalse ("1" == any1);
	assertTrue (any1 != 2L);
	assertTrue (2L != any1);
	assertTrue (any1 != "2");
	assertTrue ("2" != any1);
	assertTrue (any1 <= 1L);
	assertTrue (1L >= any1);
	assertTrue (any1 <= 2L);
	assertTrue (2L >= any1);
	assertTrue (any1 < 2L);
	assertTrue (2L > any1);
	assertTrue (any1 > 0);
	assertTrue (0 < any1);
	assertTrue (any1 >= 1L);
	assertTrue (1L <= any1);
	assertTrue (any1 >= 0);
	assertTrue (0 <= any1);

	// A char compares as a one-character string, which follows every number.
	any1 = 0x31;
	assertTrue (any1 != '1');
	assertTrue ('1' != any1);
	assertTrue (any1 < '1');
	assertTrue ('1' > any1);

	any1 = '1';
	assertTrue (any1 == '1');
	assertTrue ('1' == any1);
	assertTrue (any1 == "1");
	assertTrue ("1" == any1);
	assertTrue (any1 == Var(std::string("1")));
	assertTrue (any1 <= '1');
	assertTrue ('1' >= any1);
	assertTrue (any1 < '2');
	assertTrue ('2' > any1);
	assertTrue (any1 < "2");
	assertTrue (any1 >= "1");
	assertTrue (any1 != 0x31);
	assertTrue (any1 > 0x31);
	assertTrue (0 < any1);

	any1 = "2";
	assertTrue (any1 != any2);
	assertTrue (any1 != 1);
	assertTrue (1 != any1);
	assertTrue (any1 != "1");
	assertTrue ("1" != any1);

	any1 = 1.5;
	assertTrue (any1 == 1.5);
	assertTrue (1.5 == any1);
	assertFalse (any1 == "1.5");
	assertFalse ("1.5" == any1);
	assertTrue (any1 != 2.5);
	assertTrue (2.5 != any1);
	assertTrue (any1 != "2.5");
	assertTrue ("2.5" != any1);
	assertTrue (any1 <= 1.5);
	assertTrue (1.5 >= any1);
	assertTrue (any1 <= 2.5);
	assertTrue (2.5 >= any1);
	assertTrue (any1 < 2.5);
	assertTrue (2.5 > any1);
	assertTrue (any1 > 0);
	assertTrue (0 < any1);
	assertTrue (any1 >= 1.5);
	assertTrue (1.5 <= any1);
	assertTrue (any1 >= 0);
	assertTrue (0 <= any1);

	any1 = 1.5f;
	assertTrue (any1 == 1.5f);
	assertTrue (1.5f == any1);
	assertFalse (any1 == "1.5");
	assertFalse ("1.5" == any1);
	assertTrue (any1 != 2.5f);
	assertTrue (2.5f != any1);
	assertTrue (any1 != "2.5");
	assertTrue ("2.5" != any1);
	assertTrue (any1 <= 1.5f);
	assertTrue (1.5f >= any1);
	assertTrue (any1 <= 2.5f);
	assertTrue (2.5f >= any1);
	assertTrue (any1 < 2.5f);
	assertTrue (2.5f > any1);
	assertTrue (any1 > 0);
	assertTrue (0 < any1);
	assertTrue (any1 >= 1.5f);
	assertTrue (1.5f <= any1);
	assertTrue (any1 >= 0);
	assertTrue (0 <= any1);
}


void VarTest::testArithmeticOperators()
{
	Var any1 = 1;
	Var any2 = 2;
	Var any3 = any1 + any2;
	assertTrue (any3 == 3);
	int i = 1;
	i += any1;
	assertTrue (2 == i);

	any1 = 3;
	assertTrue ((5 - any1) == 2);
	any2 = 5;
	any3 = any2 - any1;
	assertTrue (any3 == 2);
	any3 -= 1;
	assertTrue (any3 == 1);
	i = 5;
	i -= any1;
	assertTrue (2 == i);

	any1 = 3;
	assertTrue ((5 * any1) == 15);
	any2 = 5;
	any3 = any1 * any2;
	assertTrue (any3 == 15);
	any3 *= 3;
	assertTrue (any3 == 45);
	i = 5;
	i *= any1;
	assertTrue (15 == i);

	any1 = 3;
	assertTrue ((9 / any1) == 3);
	any2 = 9;
	any3 = any2 / any1;
	assertTrue (any3 == 3);
	any3 /= 3;
	assertTrue (any3 == 1);
	i = 9;
	i /= any1;
	assertTrue (3 == i);

	any1 = 1.0f;
	any2 = .5f;
	any3 = .0f;
	any3 = any1 + any2;
	assertTrue (any3 == 1.5f);
	any3 += .5f;
	assertTrue (any3 == 2.0f);

	any1 = 1.0;
	any2 = .5;
	any3 = 0.0;
	any3 = any1 + any2;
	assertTrue (any3 == 1.5);
	any3 += .5;
	assertTrue (any3 == 2.0);

	any1 = 1;
	any2 = "2";
	try { any3 = any1 + any2; fail ("must fail"); }
	catch (InvalidArgumentException&){}
	any3 = 7;
	try { any3 += any2; fail ("must fail"); }
	catch (InvalidArgumentException&){}
	assertTrue (any3 == 7);
	assertTrue (1 + any3 == 8);

	any1 = "123";
	any2 = "456";
	any3 = any1 + any2;
	assertTrue (any3 == "123456");
	any2 = "789";
	any3 += any2;
	assertTrue (any3 == "123456789");
	assertTrue (("xyz" + any3) == "xyz123456789");

	try	{ any3 = any1 - any2; fail ("must fail"); }
	catch (InvalidArgumentException&){}

	try	{ any3 -= any2;	fail ("must fail");	}
	catch (InvalidArgumentException&){}

	try	{ any3 = any1 * any2; fail ("must fail"); }
	catch (InvalidArgumentException&){}

	try { any3 *= any2;	fail ("must fail");	}
	catch (InvalidArgumentException&){}

	try { any3 = any1 / any2; fail ("must fail"); }
	catch (InvalidArgumentException&){}

	try { any3 /= any2; fail ("must fail");	}
	catch (InvalidArgumentException&){}

	any1 = 10;

	assertTrue (any1++ == 10);
	assertTrue (any1 == 11);
	assertTrue (++any1 == 12);

	assertTrue (any1-- == 12);
	assertTrue (any1 == 11);
	assertTrue (--any1 == 10);

	any1 = 1.23;

	try { ++any1; fail ("must fail"); }
	catch (InvalidArgumentException&){}

	try { any1++; fail ("must fail"); }
	catch (InvalidArgumentException&){}

	try { --any1; fail ("must fail"); }
	catch (InvalidArgumentException&){}

	try { any1--; fail ("must fail"); }
	catch (InvalidArgumentException&){}
}


void VarTest::testLimitsInt()
{
	testLimitsSigned<Int16, Int8>();
	testLimitsSigned<Int32, Int8>();
	testLimitsSigned<Int64, Int8>();
	testLimitsFloatToInt<float, Int8>();
	testLimitsFloatToInt<double, Int8>();

	testLimitsSigned<Int32, Int16>();
	testLimitsSigned<Int64, Int16>();
	testLimitsFloatToInt<float, Int16>();
	testLimitsFloatToInt<double, Int16>();

	testLimitsSigned<Int64, Int32>();
	testLimitsFloatToInt<float, Int32>();
	testLimitsFloatToInt<double, Int32>();

	testLimitsFloatToInt<float, Int64>();
	testLimitsFloatToInt<double, Int64>();

	testLimitsSignedUnsigned<Int8, UInt8>();
	testLimitsSignedUnsigned<Int16, UInt8>();
	testLimitsSignedUnsigned<Int32, UInt8>();
	testLimitsSignedUnsigned<Int64, UInt8>();
	testLimitsFloatToInt<float, UInt8>();
	testLimitsFloatToInt<double, UInt8>();

	testLimitsSignedUnsigned<Int8, UInt16>();
	testLimitsSignedUnsigned<Int16, UInt16>();
	testLimitsSignedUnsigned<Int32, UInt16>();
	testLimitsSignedUnsigned<Int64, UInt16>();
	testLimitsFloatToInt<float, UInt16>();
	testLimitsFloatToInt<double, UInt16>();

	testLimitsSignedUnsigned<Int8, UInt32>();
	testLimitsSignedUnsigned<Int16, UInt32>();
	testLimitsSignedUnsigned<Int32, UInt32>();
	testLimitsSignedUnsigned<Int64, UInt32>();
	testLimitsFloatToInt<float, UInt32>();
	testLimitsFloatToInt<double, UInt32>();

	testLimitsSignedUnsigned<Int8, UInt64>();
	testLimitsSignedUnsigned<Int16, UInt64>();
	testLimitsSignedUnsigned<Int32, UInt64>();
	testLimitsSignedUnsigned<Int64, UInt64>();
	testLimitsFloatToInt<float, UInt64>();
	testLimitsFloatToInt<double, UInt64>();

	testLimitsUnsigned<UInt16, UInt8>();
	testLimitsUnsigned<UInt32, UInt8>();
	testLimitsUnsigned<UInt64, UInt8>();

	testLimitsUnsigned<UInt32, UInt16>();
	testLimitsUnsigned<UInt64, UInt16>();

	testLimitsUnsigned<UInt64, UInt32>();
}


void VarTest::testLimitsFloat()
{
	if (std::numeric_limits<double>::max() != std::numeric_limits<float>::max())
	{
		constexpr double iMin = -1 * std::numeric_limits<float>::max();
		Var da = iMin * 10;
		try { [[maybe_unused]] float f; f = da; fail("must throw", __LINE__, __FILE__); }
		catch (RangeException&) {}

		constexpr double iMax = std::numeric_limits<float>::max();
		da = iMax * 10;
		try { [[maybe_unused]] float f; f = da; fail("must throw", __LINE__, __FILE__); }
		catch (RangeException&) {}
	}

	int64_t i = std::numeric_limits<int>::max();
	Var anyInt = i;
	try { (void) anyInt.convert<float>(); fail("must throw", __LINE__, __FILE__); }
	catch (RangeException&) {}

	Var anyFloat = 1.0f;
	anyFloat = i;
	(void) anyFloat.convert<int>();
	assertTrue (anyFloat.convert<int64_t>() == i);

	try { (void) static_cast<float>(anyFloat); fail("must throw", __LINE__, __FILE__); }
	catch (Poco::RangeException&) {}

	i = std::numeric_limits<int64_t>::max();
	anyInt = i;

	float f = 0.f;
	try { f = anyInt.convert<float>(); fail("must throw", __LINE__, __FILE__); }
	catch (Poco::RangeException&) {}
	i = static_cast<int64_t>(f);
	assertTrue (0 == i);

	double d = 0.;
	try { d = anyInt.convert<double>(); fail("must throw", __LINE__, __FILE__); }
	catch (Poco::RangeException&) {}
	i = static_cast<int64_t>(d);
	assertTrue (0 == i);
}


void VarTest::testCtor()
{
	// this is mainly to test a reported compiler error with assignment on HP aCC.
	// (SF# 1733964)

	Var a1(42);
	Var a2(a1);
	Var a3;

	a3 = a1;

	assertTrue (a2 == 42);
	assertTrue (a3 == 42);
}


void VarTest::testIsStruct()
{
	std::string s1("string");
	Poco::Int8 s2(-23);
	Poco::Int16 s3(-33);
	Poco::Int32 s4(-388);
	Poco::Int64 s5(-23823838);
	Poco::UInt8 s6(32u);
	Poco::UInt16 s7(16000u);
	Poco::UInt32 s8(334234u);
	Poco::UInt64 s9(2328328382u);
	float s10(13.333f);
	double s11(13.555);
	bool s12(true);
	char s13('c');
	long s14(232323);
	unsigned long s15(21233232u);
	long long s16(-23823838);
	unsigned long s17(2328328382u);
	std::vector<Var> s18;
	Struct<std::string> s19;
	Struct<int> s20;

	Var d1(s1);
	Var d2(s2);
	Var d3(s3);
	Var d4(s4);
	Var d5(s5);
	Var d6(s6);
	Var d7(s7);
	Var d8(s8);
	Var d9(s9);
	Var d10(s10);
	Var d11(s11);
	Var d12(s12);
	Var d13(s13);
	Var d14(s14);
	Var d15(s15);
	Var d16(s16);
	Var d17(s17);
	Var d18(s18);
	Var d19(s19);
	Var d20(s20);

	assertTrue (!d1.isStruct());
	assertTrue (!d2.isStruct());
	assertTrue (!d3.isStruct());
	assertTrue (!d4.isStruct());
	assertTrue (!d5.isStruct());
	assertTrue (!d6.isStruct());
	assertTrue (!d7.isStruct());
	assertTrue (!d8.isStruct());
	assertTrue (!d9.isStruct());
	assertTrue (!d10.isStruct());
	assertTrue (!d11.isStruct());
	assertTrue (!d12.isStruct());
	assertTrue (!d13.isStruct());
	assertTrue (!d14.isStruct());
	assertTrue (!d15.isStruct());
	assertTrue (!d16.isStruct());
	assertTrue (!d17.isStruct());
	assertTrue (!d18.isStruct());
	assertTrue (d19.isStruct());
	assertTrue (d20.isStruct());
}


void VarTest::testIsArray()
{
	std::string s1("string");
	Poco::Int8 s2(-23);
	Poco::Int16 s3(-33);
	Poco::Int32 s4(-388);
	Poco::Int64 s5(-23823838);
	Poco::UInt8 s6(32u);
	Poco::UInt16 s7(16000u);
	Poco::UInt32 s8(334234u);
	Poco::UInt64 s9(2328328382u);
	float s10(13.333f);
	double s11(13.555);
	bool s12(true);
	char s13('c');
	long s14(232323);
	unsigned long s15(21233232u);
	long long s16(-23823838);
	unsigned long long s17(2328328382u);
	std::vector<Var> s18;
	DynamicStruct s19;

	Var d0;
	Var d1(s1);
	Var d2(s2);
	Var d3(s3);
	Var d4(s4);
	Var d5(s5);
	Var d6(s6);
	Var d7(s7);
	Var d8(s8);
	Var d9(s9);
	Var d10(s10);
	Var d11(s11);
	Var d12(s12);
	Var d13(s13);
	Var d14(s14);
	Var d15(s15);
	Var d16(s16);
	Var d17(s17);
	Var d18(s18);
	Var d19(s19);

	assertTrue (!d0.isArray());
	assertTrue (!d1.isArray());
	assertTrue (!d2.isArray());
	assertTrue (!d3.isArray());
	assertTrue (!d4.isArray());
	assertTrue (!d5.isArray());
	assertTrue (!d6.isArray());
	assertTrue (!d7.isArray());
	assertTrue (!d8.isArray());
	assertTrue (!d9.isArray());
	assertTrue (!d10.isArray());
	assertTrue (!d11.isArray());
	assertTrue (!d12.isArray());
	assertTrue (!d13.isArray());
	assertTrue (!d14.isArray());
	assertTrue (!d15.isArray());
	assertTrue (!d16.isArray());
	assertTrue (!d17.isArray());
	assertTrue (d18.isArray());
	assertTrue (!d19.isArray());
}


void VarTest::testArrayIdxOperator()
{
	std::string s1("string");
	Poco::Int8 s2(-23);
	Poco::Int16 s3(-33);
	Poco::Int32 s4(-388);
	Poco::Int64 s5(-23823838);
	Poco::UInt8 s6(32u);
	Poco::UInt16 s7(16000u);
	Poco::UInt32 s8(334234u);
	Poco::UInt64 s9(2328328382u);
	float s10(13.333f);
	double s11(13.555);
	bool s12(true);
	char s13('c');
	long s14(232323);
	unsigned long s15(21233232u);
	long long s16(-23823838);
	unsigned long long s17(2328328382u);
	std::vector<Var> s18;
	s18.push_back(s1);
	s18.push_back(s2);
	DynamicStruct s19;

	Var d1(s1);
	Var d2(s2);
	Var d3(s3);
	Var d4(s4);
	Var d5(s5);
	Var d6(s6);
	Var d7(s7);
	Var d8(s8);
	Var d9(s9);
	Var d10(s10);
	Var d11(s11);
	Var d12(s12);
	Var d13(s13);
	Var d14(s14);
	Var d15(s15);
	Var d16(s16);
	Var d17(s17);
	Var d18(s18);
	Var d19(s19);

	testGetIdxMustThrow(d1, 0);
	testGetIdxMustThrow(d2, 0);
	testGetIdxMustThrow(d3, 0);
	testGetIdxMustThrow(d4, 0);
	testGetIdxMustThrow(d5, 0);
	testGetIdxMustThrow(d6, 0);
	testGetIdxMustThrow(d7, 0);
	testGetIdxMustThrow(d8, 0);
	testGetIdxMustThrow(d9, 0);
	testGetIdxMustThrow(d10, 0);
	testGetIdxMustThrow(d11, 0);
	testGetIdxMustThrow(d12, 0);
	testGetIdxMustThrow(d13, 0);
	testGetIdxMustThrow(d14, 0);
	testGetIdxMustThrow(d15, 0);
	testGetIdxMustThrow(d16, 0);
	testGetIdxMustThrow(d17, 0);
	testGetIdx(d18, 0, s1);
	testGetIdx(d18, 1, s2);

	testGetIdxMustThrow(d1, 1);
	testGetIdxMustThrow(d2, 1);
	testGetIdxMustThrow(d3, 1);
	testGetIdxMustThrow(d4, 1);
	testGetIdxMustThrow(d5, 1);
	testGetIdxMustThrow(d6, 1);
	testGetIdxMustThrow(d7, 1);
	testGetIdxMustThrow(d8, 1);
	testGetIdxMustThrow(d9, 1);
	testGetIdxMustThrow(d10, 1);
	testGetIdxMustThrow(d11, 1);
	testGetIdxMustThrow(d12, 1);
	testGetIdxMustThrow(d13, 1);
	testGetIdxMustThrow(d14, 1);
	testGetIdxMustThrow(d15, 1);
	testGetIdxMustThrow(d16, 1);
	testGetIdxMustThrow(d17, 1);
	testGetIdxMustThrow(d19, 1);
}


void VarTest::testDynamicStructBasics()
{
	DynamicStruct aStruct;
	assertTrue (aStruct.empty());
	assertTrue (aStruct.size() == 0);
	assertTrue (aStruct.members().empty());

	aStruct.insert("First Name", "Little");
	assertTrue (!aStruct.empty());
	assertTrue (aStruct.size() == 1);
	assertTrue (*(aStruct.members().begin()) == "First Name");
	assertTrue (aStruct["First Name"] == "Little");
	aStruct.insert("Last Name", "POCO");
	assertTrue (aStruct.members().size() == 2);
	aStruct.erase("First Name");
	assertTrue (aStruct.size() == 1);
	assertTrue (*(aStruct.members().begin()) == "Last Name");
	aStruct.clear();
	assertTrue (aStruct.size() == 0);
}


void VarTest::testOrderedDynamicStructBasics()
{
	OrderedDynamicStruct aStruct;
	assertTrue(aStruct.empty());
	assertTrue(aStruct.size() == 0);
	assertTrue(aStruct.members().empty());

	aStruct.insert("First Name", "Little");
	assertTrue(!aStruct.empty());
	assertTrue(aStruct.size() == 1);
	assertTrue(*(aStruct.members().begin()) == "First Name");
	assertTrue(aStruct["First Name"] == "Little");
	aStruct.insert("Last Name", "POCO");
	assertTrue(aStruct.members().size() == 2);
	aStruct.erase("First Name");
	assertTrue(aStruct.size() == 1);
	assertTrue(*(aStruct.members().begin()) == "Last Name");
	aStruct.insert("Age", 1);
	assertTrue(aStruct["Age"] == 1);
	assertTrue(aStruct.members().size() == 2);
	assertTrue(*(aStruct.members().begin()) == "Last Name");
	aStruct.clear();
	assertTrue(aStruct.size() == 0);
}


void VarTest::testDynamicStructEmptyString()
{
	DynamicStruct aStruct;
	aStruct["Empty"] = "";
	aStruct["Space"] = " ";
	assertEqual(aStruct.toString(true), "{ \"Empty\": \"\", \"Space\": \" \" }");
}


void VarTest::testDynamicStructNoEscapeString()
{
	DynamicStruct aStruct;
	aStruct["Birthday"] = "{ \"Day\": 12, \"Month\": \"May\", \"Year\": 2005 }";
	assertEqual(aStruct.toString(false), "{ \"Birthday\": { \"Day\": 12, \"Month\": \"May\", \"Year\": 2005 } }");
}


void VarTest::testDynamicStructString()
{
	DynamicStruct aStruct;
	aStruct["First Name"] = "Junior";
	aStruct["Last Name"] = "POCO";
	Var a1(aStruct);
	assertTrue (a1["First Name"] == "Junior");
	assertTrue (a1["Last Name"] == "POCO");
	a1["First Name"] = "Senior";
	assertTrue (a1["First Name"] == "Senior");
	testGetIdxMustThrow(a1, 0);

	Struct<std::string> s1;
	s1["1"] = 1;
	s1["2"] = 2;
	s1["3"] = 3;

	Struct<std::string> s2(s1);
	assertTrue (s2["1"] == 1);
	assertTrue (s2["2"] == 2);
	assertTrue (s2["3"] == 3);

	std::map<std::string, int> m1;
	m1["1"] = 1;
	m1["2"] = 2;
	m1["3"] = 3;

	Struct<std::string> m2(m1);
	assertTrue (m2["1"] == 1);
	assertTrue (m2["2"] == 2);
	assertTrue (m2["3"] == 3);
}


void VarTest::testOrderedDynamicStructString()
{
	OrderedDynamicStruct aStruct;
	aStruct["First Name"] = "Junior";
	aStruct["Last Name"] = "POCO";
	Var a1(aStruct);
	assertTrue(a1["First Name"] == "Junior");
	assertTrue(a1["Last Name"] == "POCO");
	a1["First Name"] = "Senior";
	assertTrue(a1["First Name"] == "Senior");
	testGetIdxMustThrow(a1, 0);

	using OrderedStruct = OrderedDynamicStruct;
	OrderedStruct s1;
	s1["1"] = 1;
	s1["2"] = 2;
	s1["3"] = 3;

	OrderedStruct s2(s1);
	assertTrue(s2["1"] == 1);
	assertTrue(s2["2"] == 2);
	assertTrue(s2["3"] == 3);

	OrderedMap<std::string, int> m1;
	m1["2"] = 2;
	m1["1"] = 1;
	m1["3"] = 3;
	assertTrue (m1.begin()->first == "2");
	assertTrue(m1.begin()->second == 2);

	OrderedStruct m2(m1);
	assertTrue(m2["1"] == 1);
	assertTrue(m2["2"] == 2);
	assertTrue(m2["3"] == 3);
}


void VarTest::testDynamicStructInt()
{
	Dynamic::Struct<int> aStruct;
	aStruct[0] = "Junior";
	aStruct[1] = "POCO";
	aStruct[2] = 10;
	Var a1(aStruct);
	assertTrue (a1[0]== "Junior");
	assertTrue (a1[1]== "POCO");
	assertTrue (a1[2]== 10);
	a1[0] = "Senior";
	assertTrue (a1[0] == "Senior");

	Struct<int> s1;
	s1[1] = "1";
	s1[2] = "2";
	s1[3] = "3";

	Struct<int> s2(s1);
	assertTrue (s2[1] == "1");
	assertTrue (s2[2] == "2");
	assertTrue (s2[3] == "3");

	std::map<int, std::string> m1;
	m1[1] = "1";
	m1[2] = "2";
	m1[3] = "3";

	Struct<int> m2(m1);
	assertTrue (m2[1] == "1");
	assertTrue (m2[2] == "2");
	assertTrue (m2[3] == "3");
}


void VarTest::testOrderedDynamicStructInt()
{
	typedef Struct<int, OrderedMap<int, Var>, OrderedSet<int> > OrderedStruct;
	OrderedStruct aStruct;
	aStruct[0] = "POCO";
	aStruct[1] = "Junior";
	aStruct[2] = 100;
	aStruct[3] = 10;

	Var a1(aStruct);
	assertTrue(a1[0] == "POCO");
	assertTrue(a1[1] == "Junior");
	assertTrue(a1[2] == 100);
	assertTrue(a1[3] == 10);
	a1[0] = "Senior";
	assertTrue(a1[0] == "Senior");

	OrderedStruct s1;
	s1[1] = "1";
	s1[2] = "2";
	s1[3] = "3";

	OrderedStruct s2(s1);
	assertTrue(s2[1] == "1");
	assertTrue(s2[2] == "2");
	assertTrue(s2[3] == "3");

	OrderedMap<int, std::string> m1;
	m1[1] = "2";
	m1[2] = "1";
	m1[3] = "3";

	OrderedStruct m2(m1);
	assertTrue(m2[1] == "2");
	assertTrue(m2[2] == "1");
	assertTrue(m2[3] == "3");
}


void VarTest::testDynamicPair()
{
	Pair<int> aPair;
	assertTrue (0 == aPair.first());
	try
	{
		std::string s = aPair.second().convert<std::string>();
		fail ("must fail");
	}
	catch (InvalidAccessException&) { }

	Var va(aPair);
	assertTrue ("{ \"0\": null }" == va.convert<std::string>());
	assertTrue (aPair.toString() == va.convert<std::string>());

	aPair = Pair<int>(4, "123");
	assertTrue ("123" == aPair.second());

	va = aPair;
	assertTrue ("{ \"4\": \"123\" }" == va.convert<std::string>());
	assertTrue (aPair.toString() == va.convert<std::string>());

	int i = 1;
	std::string s = "2";
	Pair<int> iPair(i, s);
	assertTrue (1 == iPair.first());
	assertTrue ("2" == iPair.second());

	Pair<std::string> sPair(s, i);
	assertTrue ("2" == sPair.first());
	assertTrue (1 == sPair.second());

	std::pair<int, std::string> p = std::make_pair(i, s);
	Pair<int> pPair(p);
	assertTrue (1 == pPair.first());
	assertTrue ("2" == pPair.second());

	Var vp(pPair);
	assertTrue ("{ \"1\": \"2\" }" == vp.convert<std::string>());
	assertTrue (pPair.toString() == vp.convert<std::string>());

	Var vs(sPair);
	assertTrue ("{ \"2\": 1 }" == vs.convert<std::string>());
	assertTrue (sPair.toString() == vs.convert<std::string>());
}


void VarTest::testArrayToString()
{
	std::string s1("string");
	Poco::Int8 s2(23);
	std::vector<Var> s16;
	s16.push_back(s1);
	s16.push_back(s2);
	Var a1(s16);
	std::string res = a1.convert<std::string>();
	std::string expected("[ \"string\", 23 ]");
	assertTrue (res == expected);
}


void VarTest::testArrayToStringEscape()
{
	std::string s1("\"quoted string\"");
	Poco::Int8 s2(23);
	std::vector<Var> s16;
	s16.push_back(s1);
	s16.push_back(s2);
	Var a1(s16);
	std::string res = a1.convert<std::string>();
	std::string expected("[ \"\\\"quoted string\\\"\", 23 ]");
	assertTrue (res == expected);
}


void VarTest::testStructToString()
{
	DynamicStruct aStruct;
	aStruct["First Name"] = "Junior";
	aStruct["Last Name"] = "POCO";
	aStruct["Age"] = 1;
	Var a1(aStruct);
	std::string res = a1.convert<std::string>();
	std::string expected = "{ \"Age\": 1, \"First Name\": \"Junior\", \"Last Name\": \"POCO\" }";
	assertTrue (res == expected);
	assertTrue (aStruct.toString() == res);
}


void VarTest::testOrderedStructToString()
{
	OrderedDynamicStruct aStruct;
	aStruct["First Name"] = "Junior";
	aStruct["Last Name"] = "POCO";
	aStruct["Age"] = 1;
	Var a1(aStruct);
	std::string res = a1.convert<std::string>();
	std::string expected = "{ \"First Name\": \"Junior\", \"Last Name\": \"POCO\", \"Age\": 1 }";
	assertTrue(res == expected);
	assertTrue(aStruct.toString() == res);
}


void VarTest::testStructToStringEscape()
{
	DynamicStruct aStruct;
	aStruct["Value"] = "Value with \" and \n";
	Var a1(aStruct);
	std::string res = a1.convert<std::string>();
	std::string expected = "{ \"Value\": \"Value with \\\" and \\n\" }";
	assertTrue (res == expected);
	assertTrue (aStruct.toString() == res);
}


void VarTest::testArrayOfStructsToString()
{
	std::vector<Var> s16;
	DynamicStruct aStruct;
	aStruct["First Name"] = "Junior";
	aStruct["Last Name"] = "POCO";
	aStruct["Age"] = 1;
	s16.push_back(aStruct);
	aStruct["First Name"] = "Senior";
	aStruct["Last Name"] = "POCO";
	aStruct["Age"] = 100;
	s16.push_back(aStruct);
	std::vector<Var> s16Cpy = s16;
	// recursive arrays!
	s16Cpy.push_back(s16);
	s16.push_back(s16Cpy);
	Var a1(s16);
	std::string res = a1.convert<std::string>();
	std::string expected = "[ "
						"{ \"Age\": 1, \"First Name\": \"Junior\", \"Last Name\": \"POCO\" }, "
						"{ \"Age\": 100, \"First Name\": \"Senior\", \"Last Name\": \"POCO\" }, "
							"[ "
							"{ \"Age\": 1, \"First Name\": \"Junior\", \"Last Name\": \"POCO\" }, "
							"{ \"Age\": 100, \"First Name\": \"Senior\", \"Last Name\": \"POCO\" }, "
								"[ "
								"{ \"Age\": 1, \"First Name\": \"Junior\", \"Last Name\": \"POCO\" }, "
								"{ \"Age\": 100, \"First Name\": \"Senior\", \"Last Name\": \"POCO\" } "
								"] ] ]";

	assertTrue (res == expected);
	assertTrue (a1.toString() == res);
}


void VarTest::testStructWithArraysToString()
{
	std::string s1("string");
	Poco::Int8 s2(23);
	std::vector<Var> s16;
	s16.push_back(s1);
	s16.push_back(s2);
	Var a1(s16);
	DynamicStruct addr;
	addr["Number"] = 4;
	addr["Street"] = "Unknown";
	addr["Country"] = "Carinthia";
	DynamicStruct aStruct;
	aStruct["First Name"] = "Junior";
	aStruct["Last Name"] = a1;
	aStruct["Age"] = 1;
	aStruct["Address"] = addr;
	Var a2(aStruct);
	std::string res = a2.convert<std::string>();
	std::string expected = "{ \"Address\": { \"Country\": \"Carinthia\", \"Number\": 4, \"Street\": \"Unknown\" }, "
								"\"Age\": 1, \"First Name\": \"Junior\", \"Last Name\": [ \"string\", 23 ] }";

	assertTrue (res == expected);
	assertTrue (aStruct.toString() == res);
}


void VarTest::testJSONDeserializeString()
{
	Var a("test");
	std::string tst = Var::toString(a);
	Var b = Var::parse(tst);
	assertTrue (b.convert<std::string>() == "test");

	Var c('c');
	tst = Var::toString(c);
	Var b2 = Var::parse(tst);
	char cc = b2.convert<char>();
	assertTrue (cc == 'c');

	tst = "{ \"a\": \"1\", \"b\": \"2\" \n}";
	a = Var::parse(tst);
	assertTrue (a.toString() == "{ \"a\": \"1\", \"b\": \"2\" }");

	tst = "{ \"a\": \"1\", \"b\": \"2\"\n}";
	a = Var::parse(tst);
	assertTrue (a.toString() == "{ \"a\": \"1\", \"b\": \"2\" }");

	tst = "{ \"message\": \"escape\\b\\f\\n\\r\\t\", \"path\": \"\\/dev\\/null\", \"zero\": null }";
	a = Var::parse(tst);
	assertTrue(a.toString() == "{ \"message\": \"escape\\b\\f\\n\\r\\t\", \"path\": \"/dev/null\", \"zero\": null }");
}


void VarTest::testJSONDeserializePrimitives()
{
	Poco::Int8 i8(-12);
	Poco::UInt16 u16(2345);
	Poco::Int32 i32(-24343);
	Poco::UInt64 u64(1234567890);
	u64 *= u64;
	bool b = false;
	float f = 3.1415f;
	double d = 3.1415;

	std::string s8 = Var::toString(i8);
	std::string s16 = Var::toString(u16);
	std::string s32 = Var::toString(i32);
	std::string s64 = Var::toString(u64);
	std::string sb = Var::toString(b);
	std::string sf = Var::toString(f);
	std::string sd = Var::toString(d);
	Var a8 = Var::parse(s8);
	Var a16 = Var::parse(s16);
	Var a32 = Var::parse(s32);
	Var a64 = Var::parse(s64);
	Var ab = Var::parse(sb);
	Var af = Var::parse(sf);
	Var ad = Var::parse(sd);
	assertTrue (a8 == i8);
	assertTrue (a16 == u16);
	assertTrue (a32 == i32);
	assertTrue (a64 == u64);
	assertTrue (ab == b);
	assertTrue (af.convert<float>() == f);
	assertTrue (ad == d);
}


void VarTest::testJSONDeserializeArray()
{
	Poco::Int8 i8(-12);
	Poco::UInt16 u16(2345);
	Poco::Int32 i32(-24343);
	Poco::UInt64 u64(1234567890);
	u64 *= u64;
	bool b = false;
	float f = 3.1415f;
	double d = 3.1415;
	std::string s("test string");
	char c('x');
	std::vector<Var> aVec;
	aVec.push_back(i8);
	aVec.push_back(u16);
	aVec.push_back(i32);
	aVec.push_back(u64);
	aVec.push_back(b);
	aVec.push_back(f);
	aVec.push_back(d);
	aVec.push_back(s);
	aVec.push_back(c);

	std::string sVec = Var::toString(aVec);
	Var a = Var::parse(sVec);
	assertTrue (a[0] == i8);
	assertTrue (a[1] == u16);
	assertTrue (a[2] == i32);
	assertTrue (a[3] == u64);
	assertTrue (a[4] == b);
	assertTrue (a[5].convert<float>() == f);
	assertTrue (a[6] == d);
	assertTrue (a[7] == s);
	assertTrue (a[8].convert<char>() == c);
}


void VarTest::testJSONDeserializeComplex()
{
	Poco::Int8 i8(-12);
	Poco::UInt16 u16(2345);
	Poco::Int32 i32(-24343);
	Poco::UInt64 u64(1234567890);
	u64 *= u64;
	bool b = false;
	float f = 3.1415f;
	double d = 3.1415;
	std::string s("test string");
	char c('x');
	DynamicStruct aStr;
	aStr["i8"] = i8;
	aStr["u16"] = u16;
	aStr["i32"] = i32;
	aStr["u64"] = u64;
	aStr["b"] = b;
	aStr["f"] = f;
	aStr["d"] = d;
	aStr["s"] = s;
	aStr["c"] = c;
	std::vector<Var> aVec;
	aVec.push_back(i8);
	aVec.push_back(u16);
	aVec.push_back(i32);
	aVec.push_back(u64);
	aVec.push_back(b);
	aVec.push_back(f);
	aVec.push_back(d);
	aVec.push_back(s);
	aVec.push_back(c);
	aVec.push_back(aStr);
	aStr["vec"] = aVec;

	std::string sStr = Var::toString(aStr);
	Var a = Var::parse(sStr);
	assertTrue (a.isStruct());
	assertTrue (aStr["i8"] == i8);
	assertTrue (aStr["u16"] == u16);
	assertTrue (aStr["i32"] == i32);
	assertTrue (aStr["u64"] == u64);
	assertTrue (aStr["b"] == b);
	assertTrue (aStr["f"] == f);
	assertTrue (aStr["d"] == d);
	assertTrue (aStr["s"] == s);
	assertTrue (aStr["c"] == c);
	Var vecRet = a["vec"];
	assertTrue (vecRet.isArray());
	assertTrue (vecRet[0] == i8);
	assertTrue (vecRet[1] == u16);
	assertTrue (vecRet[2] == i32);
	assertTrue (vecRet[3] == u64);
	assertTrue (vecRet[4] == b);
	assertTrue (vecRet[5].convert<float>() == f);
	assertTrue (vecRet[6] == d);
	assertTrue (vecRet[7] == s);
	assertTrue (vecRet[8].convert<char>() == c);
	Var strRet = vecRet[9];
	assertTrue (strRet.isStruct());
}


void VarTest::testJSONDeserializeStruct()
{
	Poco::Int8 i8(-12);
	Poco::UInt16 u16(2345);
	Poco::Int32 i32(-24343);
	Poco::UInt64 u64(1234567890);
	u64 *= u64;
	bool b = false;
	float f = 3.1415f;
	double d = 3.1415;
	std::string s("test string");
	char c('x');
	DynamicStruct aStr;
	aStr["i8"] = i8;
	aStr["u16"] = u16;
	aStr["i32"] = i32;
	aStr["u64"] = u64;
	aStr["b"] = b;
	aStr["f"] = f;
	aStr["d"] = d;
	aStr["s"] = s;
	aStr["c"] = c;

	std::string sStr = Var::toString(aStr);
	Var a = Var::parse(sStr);
	assertTrue (a["i8"] == i8);
	assertTrue (a["u16"] == u16);
	assertTrue (a["i32"] == i32);
	assertTrue (a["u64"] == u64);
	assertTrue (a["b"] == b);
	assertTrue (a["f"].convert<float>() == f);
	assertTrue (a["d"] == d);
	assertTrue (a["s"] == s);
	assertTrue (a["c"].convert<char>() == c);
}


void VarTest::testJSONRoundtripStruct()
{
	Poco::Int64 i64(-1234567890);
	Poco::UInt64 u64(1234567890);
	u64 *= u64;
	bool b = false;
	double d = 3.1415;
	std::string s("test string");
	DynamicStruct aStr;
	aStr["i64"] = i64;
	aStr["u64"] = u64;
	aStr["b"] = b;
	aStr["d"] = d;
	aStr["s"] = s;

	std::string sStr = Var::toString(aStr);
	Var a = Var::parse(sStr);
	assertTrue (a["i64"].isInteger());
	assertTrue (a["u64"].type() == typeid(Poco::Int64));
	assertTrue (a["b"].isBoolean());
	assertTrue (a["d"].isNumeric());
	assertTrue (a["s"].isString());

	std::string serialized = Var::toString(a);
	assertTrue (sStr == serialized);
}


void VarTest::testJSONDeserializeArrayWrongClose()
{
	// A parser that does not advance on '}' never returns; the worker thread bounds the test
	// and may outlive it, so the flag is shared instead of living on the stack.
	const std::string inputs[] = { "[}", "[a}" };
	for (const auto& json: inputs)
	{
		auto pThrown = std::make_shared<std::atomic<bool>>(false);
		Thread thread;
		thread.startFunc([json, pThrown]()
		{
			try
			{
				Var v = Var::parse(json);
			}
			catch (SyntaxException&)
			{
				*pThrown = true;
			}
		});
		if (!thread.tryJoin(5000))
			failmsg("Var::parse did not return for " + json);
		assertTrue (*pThrown);
	}
}


void VarTest::testJSONDeserializeMalformed()
{
	const std::string inputs[] = { "[1 2]", "{\"a\":1 \"b\":2}", "[", "[1", "{", "{\"a\":1" };
	for (const auto& json: inputs)
	{
		try
		{
			Var v = Var::parse(json);
			failmsg("malformed JSON - must throw: " + json);
		}
		catch (SyntaxException&)
		{
		}
	}
}


void VarTest::testJSONDeserializeNestingLimit()
{
	const std::string arrays128 = std::string(128, '[') + std::string(128, ']');
	Var a = Var::parse(arrays128);
	assertTrue (a.isArray());

	std::string objects128;
	for (int i = 0; i < 128; ++i)
		objects128 += "{\"a\":";
	objects128 += "1" + std::string(128, '}');
	Var s = Var::parse(objects128);
	assertTrue (s.isStruct());

	const std::string arrays129 = std::string(129, '[') + std::string(129, ']');
	try
	{
		Var v = Var::parse(arrays129);
		failmsg("nesting deeper than 128 levels - must throw");
	}
	catch (SyntaxException&)
	{
	}

	const std::string objects129 = "{\"a\":" + objects128 + "}";
	try
	{
		Var v = Var::parse(objects129);
		failmsg("nesting deeper than 128 levels - must throw");
	}
	catch (SyntaxException&)
	{
	}
}


void VarTest::testDate()
{
	Poco::DateTime dtNow(2007, 3, 13, 8, 12, 15);

	Poco::Timestamp tsNow = dtNow.timestamp();
	Poco::LocalDateTime ldtNow(dtNow.timestamp());
	Var dt(dtNow);
	assertTrue (dt.isDate());
	assertTrue (dt.isTime());
	assertTrue (dt.isDateTime());
	Var ts(tsNow);
	assertTrue (ts.isDate());
	assertTrue (ts.isTime());
	assertTrue (ts.isDateTime());
	Var ldt(ldtNow);
	assertTrue (ldt.isDate());
	assertTrue (ldt.isTime());
	assertTrue (ldt.isDateTime());
	Var dtStr(dt.convert<std::string>());
	Var tsStr(ts.convert<std::string>());
	Var ldtStr(ldt.convert<std::string>());
	DateTime dtRes = dtStr.convert<DateTime>();
	LocalDateTime ldtRes = ldtStr.convert<LocalDateTime>();
	Timestamp tsRes = tsStr.convert<Timestamp>();
	assertTrue (dtNow == dtRes);
	assertTrue (ldtNow == ldtRes);
	assertTrue (tsNow == tsRes);
}


void VarTest::testUUID()
{
	Poco::UUID uuid("f1881be4-c3b7-4a47-9619-5169db5108a7");

	Var vuuid(uuid);
	assertTrue (vuuid.isUUID());

	assert (vuuid.convert<std::string>() == "f1881be4-c3b7-4a47-9619-5169db5108a7");

	assert (vuuid.extract<Poco::UUID>() == uuid);

	Var vstr(std::string("f1881be4-c3b7-4a47-9619-5169db5108a7"));
	assert (vstr.convert<Poco::UUID>() == uuid);

	Var vstr2(std::string("notAnUUID"));
	try
	{
		(void) vstr2.convert<Poco::UUID>();
		fail("not a valid UUID, must fail");
	}
	catch (Poco::SyntaxException&)
	{
	}
}


void VarTest::testGetIdxMustThrow(Var& a1, std::vector<Var>::size_type n)
{
	try
	{
		Var val1 = a1[n];
		fail("bad cast - must throw");
		val1 = 0; // silence the compiler
	}
	catch (Poco::InvalidAccessException&)
	{
	}
	catch (Poco::RangeException&)
	{
	}

	try
	{
		const Var& c1 = a1;
		const Var& cval1 = c1[n];
		fail("bad const cast - must throw");
		assertTrue (cval1 == c1); // silence the compiler
	}
	catch (Poco::InvalidAccessException&)
	{
	}
	catch (Poco::RangeException&)
	{
	}
}


void VarTest::testEmpty()
{
	Var da;
	assertTrue (da.isEmpty());
	assertTrue (da.type() == typeid(void));
	assertTrue (!da.isArray());
	assertTrue (!da.isInteger());
	assertTrue (!da.isNumeric());
	assertTrue (!da.isSigned());
	assertTrue (!da.isString());
	assertTrue (da == da);
	assertTrue (!(da != da));

	assertTrue (da != Var(1));
	assertTrue (!(da == Var(1)));
	assertTrue (Var(1) != da);
	assertTrue (!(Var(1) == da));

	da = "123";
	int i = da.convert<int>();
	assertTrue (123 == i);
	std::string s = da.extract<std::string>();
	assertTrue ("123" == s);
	assertTrue (!da.isEmpty());
	da.clear();
	assertTrue (da.isEmpty());
	assertTrue (da.type() == typeid(void));
	assertTrue (!da.isArray());
	assertTrue (!da.isInteger());
	assertTrue (!da.isNumeric());
	assertTrue (!da.isSigned());
	assertTrue (!da.isString());
	assertTrue (da == da);
	assertTrue (!(da != da));

	assertTrue (da != "");
	assertTrue ("" != da);
	assertTrue (!(da == ""));
	assertTrue (!("" == da));

	testEmptyComparisons<unsigned char>();
	testEmptyComparisons<char>();
	testEmptyComparisons<Poco::UInt8>();
	testEmptyComparisons<Poco::Int8>();
	testEmptyComparisons<Poco::UInt16>();
	testEmptyComparisons<Poco::Int16>();
	testEmptyComparisons<Poco::UInt32>();
	testEmptyComparisons<Poco::Int32>();
	testEmptyComparisons<Poco::UInt64>();
	testEmptyComparisons<Poco::Int64>();
#ifdef POCO_LONG_IS_64_BIT
	testEmptyComparisons<unsigned long>();
	testEmptyComparisons<long>();
#else
	testEmptyComparisons<unsigned long long>();
	testEmptyComparisons<long long>();
#endif
	testEmptyComparisons<float>();
	testEmptyComparisons<double>();

	try
	{
		(void) static_cast<int>(da);
		fail ("must fail");
	} catch (InvalidAccessException&) { }

	try
	{
		(void) da.extract<int>();
		fail ("must fail");
	} catch (InvalidAccessException&) { }
}


void VarTest::testIterator()
{
	Var da;
	try
	{
		(void) da.begin();
		fail("calling begin() on empty Var must throw");
	}
	catch (const InvalidAccessException&) { }

	da = Poco::Dynamic::Array();
	assertTrue(da.begin() == da.end());
	assertTrue(da.begin() <= da.end());
	assertTrue(da.begin() >= da.end());

	da = 1;
	assertTrue (!da.isEmpty());
	assertTrue (da == 1);
	assertTrue (*da.begin() == 1);
	try
	{
		da[0] = 2;
		fail ("element access on a scalar must throw");
	}
	catch (InvalidAccessException&) {}
	assertTrue (da.begin() != da.end());
	assertTrue (da.begin() <= da.end());
	assertTrue (da.begin() < da.end());
	assertTrue (da.end() >= da.begin());
	assertTrue (da.end() > da.begin());

	Var::Iterator it = da.begin();
	Var::Iterator end = da.end();
	assertTrue (it != end);
	assertTrue (++it == end);
	assertTrue (--it == da.begin());
	it++;
	assertTrue (it == end);
	try
	{
		++it;
		fail ("must fail");
	}
	catch (RangeException&) {}
	assertTrue (it == end);

	da = "abc";
	assertTrue (da.size() == 3);
	assertTrue (!da.isArray());
	assertTrue (da.isString());
	//assertTrue (da[0] == 'a');
	assertTrue (da.at(0) == 'a');
	//assertTrue (da[1] = 'b');
	assertTrue (da.at(1) == 'b');
	//assertTrue (da[2] = 'c');
	assertTrue (da.at(2) == 'c');

	da.at(0) = 'b';
	assertTrue (da.at(0) == 'b');
	// TODO: allow treatment of strings like arrays
	//da[1] = 'c';
	da.at(1) = 'c';
	assertTrue (da.at(1) == 'c');
	//da[2] = 'a';
	da.at(2) = 'a';
	assertTrue (da.at(2) == 'a');

	it = da.begin();
	end = da.end();
	assertTrue (it != end);
	assertTrue (++it != end);
	assertTrue (--it == da.begin());

	testContainerIterator<std::vector<Var> >();
	testContainerIterator<std::list<Var> >();
	testContainerIterator<std::deque<Var> >();
}


void VarTest::testIteratorSwap()
{
	static_assert(std::is_nothrow_swappable_v<Poco::Dynamic::VarIterator>);

	Poco::Dynamic::Array arr{1, 2, 3};
	Var v = arr;
	Var::Iterator it1 = v.begin();
	Var::Iterator it2 = v.end();
	static_assert(noexcept(it1.swap(it2)));
	assertTrue (it1 != it2);

	Poco::Dynamic::swap(it1, it2);
	assertTrue (it1 == v.end());
	assertTrue (it2 == v.begin());

	using std::swap;
	swap(it1, it2);
	assertTrue (it1 == v.begin());
	assertTrue (it2 == v.end());
}


void VarTest::testSharedPtr()
{
	Poco::SharedPtr<int> p = new int(42);
	{
		Var v;
		v = p;
		Var v1;
		v = v1;
		v1 = v;
	}
	assertTrue(p.referenceCount() == 1);
}

struct ProcessDummy
{
	Var &v;
	ProcessDummy(Var &var) : v(var) {}
	void operator()(const Dummy &d)
	{
		v = d;
	}
};

#define ADD_HANDLER_FOR_TYPE_WITH_VALUE(Type, Handler, Value) \
visitor.addHandler<Type>(Handler); \
if (accepted) \
{ \
	var.emplace_back(Type(Value));\
} \
else \
{ \
	warn("handler already exists for " #Type "", __LINE__, __FILE__); \
} void(0)

void VarTest::testVarVisitor()
{
	Visitor visitor;
	Var processedVar;
	auto processInt8 = [&processedVar](const Poco::Int8 &v) -> void
	{
		processedVar = v;
		std::cout << " -> Poco::Int8 ";
	};
	auto processInt16 = [&processedVar](const Poco::Int16 &v) -> void
	{
		processedVar = v;
		std::cout << " -> Poco::Int16 ";
	};
	auto processInt32 = [&processedVar](const Poco::Int32 &v) -> void
	{
		processedVar = v;
		std::cout << " -> Poco::Int32 ";
	};
	auto processInt64 = [&processedVar](const Poco::Int64 &v) -> void
	{
		processedVar = v;
		std::cout << " -> Poco::Int64 ";
	};
	auto processUInt8 = [&processedVar](const Poco::UInt8 &v) -> void
	{
		processedVar = v;
		std::cout << " -> Poco::UInt8 ";
	};
	auto processUInt16 = [&processedVar](const Poco::UInt16 &v) -> void
	{
		processedVar = v;
		std::cout << " -> Poco::UInt16 ";
	};
	auto processUInt32 = [&processedVar](const Poco::UInt32 &v) -> void
	{
		processedVar = v;
		std::cout << " -> Poco::UInt32 ";
	};
	auto processUInt64 = [&processedVar](const Poco::UInt64 &v) -> void
	{
		processedVar = v;
		std::cout << " -> Poco::UInt64 ";
	};
	auto processBool = [&processedVar](const bool &v) -> void
	{
		processedVar = v;
		std::cout << " -> bool ";
	};
	auto processChar = [&processedVar](const char &v) -> void
	{
		processedVar = v;
		std::cout << " -> char ";
	};
	auto processFloat = [&processedVar](const float &v) -> void
	{
		processedVar = v;
		std::cout << " -> float ";
	};
	auto processDouble = [&processedVar](const double &v) -> void
	{
		processedVar = v;
		std::cout << " -> double ";
	};
	auto processLong = [&processedVar](const long &v) -> void
	{
		processedVar = v;
		std::cout << " -> long ";
	};
	auto processLongLong = [&processedVar](const long long &v) -> void
	{
		processedVar = v;
		std::cout << " -> long long ";
	};
	auto processULong = [&processedVar](const unsigned long &v) -> void
	{
		processedVar = v;
		std::cout << " -> unsigned long ";
	};
	auto processULongLong = [&processedVar](const unsigned long long &v) -> void
	{
		processedVar = v;
		std::cout << " -> unsigned long long ";
	};
	auto processString = [&processedVar](const std::string &v) -> void
	{
		processedVar = v;
		std::cout << " -> string ";
	};

	std::vector<Var> var;

	using ulong = unsigned long;
	using longlong = long long;
	using ulonglong = unsigned long long;

	ProcessDummy processDummy(processedVar);

	bool accepted = false;
	accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(Poco::Int8,   processInt8,      -8);
	accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(Poco::Int16,  processInt16,     -16);
	accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(Poco::Int32,  processInt32,     -32);
	accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(Poco::Int64,  processInt64,     -64);
	accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(Poco::UInt8,  processUInt8,     8);
	accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(Poco::UInt16, processUInt16,    16);
	accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(Poco::UInt32, processUInt32,    32);
	accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(Poco::UInt64, processUInt64,    64);
	accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(bool,         processBool,      true);
	accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(char,         processChar,      'f');
	accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(float,        processFloat,     1.2f);
	accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(double,       processDouble,    2.4);
	if (typeid(long) != typeid(Poco::Int64))
	{accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(long,        processLong,      123L);}
	if (typeid(ulong) != typeid(Poco::UInt64))
	{accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(ulong,       processULong,     124UL);}
	if (typeid(longlong) != typeid(Poco::Int64))
	{accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(longlong,    processLongLong,  123123LL);}
	if (typeid(ulonglong) != typeid(Poco::UInt64))
	{accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(ulonglong,   processULongLong, 124124ULL);}
	accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(std::string,  processString,    "hello world");
	accepted = ADD_HANDLER_FOR_TYPE_WITH_VALUE(Dummy,        processDummy,     42);

	for (const auto &v : var)
	{
		std::cout << "handle type : " << v.typeName();
		if (visitor.visit(v))
		{
			if (v.type() != typeid(Dummy))
			{
				std::cout  << " [" << v.toString() << "] ... ";
				assertTrue(v == processedVar);
			}
			else
			{
				std::cout  << " [" << v.extract<Dummy>() << "] ... ";
				assertTrue(v.extract<Dummy>() == processedVar.extract<Dummy>());
			}
			std::cout << " ok" << '\n';
		}
		else
		{
			std::cout << " fail" << '\n';
			fail(Poco::format("failed type handle : %s", v.typeName()), __LINE__, __FILE__);
		}
	}
}


void VarTest::testAssignFromOwnContent()
{
	const std::string text(100, 'x');

	DynamicStruct inner;
	inner["text"] = text;
	DynamicStruct outer;
	outer["inner"] = inner;

	Var var = outer;
	var = var["inner"];
	assertTrue (var.isStruct());
	assertTrue (var["text"].extract<std::string>() == text);

	var = outer;
	var = std::move(var["inner"]);
	assertTrue (var.isStruct());
	assertTrue (var["text"].extract<std::string>() == text);

	const std::vector<Var> innerVector{text, 1};
	const std::vector<Var> outerVector{innerVector, 2};

	var = outerVector;
	var = var[0];
	assertTrue (var.isVector());
	assertTrue (var[0].extract<std::string>() == text);

	var = outerVector;
	var = std::move(var[0]);
	assertTrue (var.isVector());
	assertTrue (var[0].extract<std::string>() == text);

	var = text;
	var = var.extract<std::string>();
	assertTrue (var.extract<std::string>() == text);

	var = std::move(var.extract<std::string>());
	assertTrue (var.extract<std::string>() == text);

	var = 42;
	var = var.extract<int>();
	assertTrue (var.extract<int>() == 42);
}


void VarTest::testEmplace()
{
	Var var;
	std::string& text = var.emplace<std::string>(3, 'a');
	assertTrue (text == "aaa");
	assertTrue (var.type() == typeid(std::string));
	assertTrue (&text == &var.extract<std::string>());

	var = std::string(100, 'x');
	var.emplace<std::string>(var.extract<std::string>(), 0, 50);
	assertTrue (var.extract<std::string>() == std::string(50, 'x'));

	var = std::vector<Var>{Var(std::string(40, 'v'))};
	var.emplace<std::string>(var[0].extract<std::string>(), 0, 20);
	assertTrue (var.extract<std::string>() == std::string(20, 'v'));

	var = 42;
	const ThrowOnCopy throwing(true);
	try
	{
		var.emplace<ThrowOnCopy>(throwing);
		fail ("construction must throw");
	}
	catch (RuntimeException&)
	{
	}
	assertTrue (var.type() == typeid(int));
	assertTrue (var.extract<int>() == 42);
}


void VarTest::testExtractMutable()
{
	Var var = std::string("abc");
	var.extract<std::string>().append("def");
	assertTrue (var.extract<std::string>() == "abcdef");

	try
	{
		(void) var.extract<int>();
		fail ("extract of a different type must throw");
	}
	catch (BadCastException&)
	{
	}

	Var empty;
	try
	{
		(void) empty.extract<std::string>();
		fail ("extract of an empty Var must throw");
	}
	catch (InvalidAccessException&)
	{
	}
}


void VarTest::testSwap()
{
	using BigValue = std::array<Poco::UInt64, 16>;
	const BigValue big1{1, 2, 3};
	const BigValue big2{4, 5, 6};

	Var local = 1;
	Var heap = big1;
	Var empty;
#ifndef POCO_NO_SOO
	assertTrue (local.isLocal());
#endif
	assertFalse (heap.isLocal());

	local.swap(empty);
	assertTrue (local.isEmpty());
	assertTrue (empty.extract<int>() == 1);
	local.swap(empty);
	assertTrue (empty.isEmpty());
	assertTrue (local.extract<int>() == 1);

	empty.swap(local);
	assertTrue (local.isEmpty());
	assertTrue (empty.extract<int>() == 1);
	empty.swap(local);
	assertTrue (empty.isEmpty());
	assertTrue (local.extract<int>() == 1);

	local.swap(heap);
	assertTrue (local.extract<BigValue>() == big1);
	assertTrue (heap.extract<int>() == 1);
	local.swap(heap);
	assertTrue (local.extract<int>() == 1);
	assertTrue (heap.extract<BigValue>() == big1);

	heap.swap(local);
	assertTrue (local.extract<BigValue>() == big1);
	assertTrue (heap.extract<int>() == 1);
	heap.swap(local);
	assertTrue (local.extract<int>() == 1);
	assertTrue (heap.extract<BigValue>() == big1);

	Var otherHeap = big2;
	heap.swap(otherHeap);
	assertTrue (heap.extract<BigValue>() == big2);
	assertTrue (otherHeap.extract<BigValue>() == big1);
	otherHeap.swap(heap);
	assertTrue (heap.extract<BigValue>() == big1);
	assertTrue (otherHeap.extract<BigValue>() == big2);

	Var otherLocal = std::string("abc");
	local.swap(otherLocal);
	assertTrue (local.extract<std::string>() == "abc");
	assertTrue (otherLocal.extract<int>() == 1);
	otherLocal.swap(local);
	assertTrue (local.extract<int>() == 1);
	assertTrue (otherLocal.extract<std::string>() == "abc");

	local.swap(local);
	assertTrue (local.extract<int>() == 1);
	heap.swap(heap);
	assertTrue (heap.extract<BigValue>() == big1);

	using std::swap;
	swap(local, heap);
	assertTrue (local.extract<BigValue>() == big1);
	assertTrue (heap.extract<int>() == 1);
	static_assert(std::is_nothrow_swappable_v<Var>);
}


void VarTest::testOverAlignedValue()
{
	const std::vector<Var> values(4, Var(OverAligned{7}));
	for (const auto& value: values)
	{
		assertFalse (value.isLocal());
		const OverAligned& extracted = value.extract<OverAligned>();
		// volatile, so that the compiler cannot fold the check from the alignment of the type
		const volatile std::uintptr_t address = std::bit_cast<std::uintptr_t>(&extracted);
		assertTrue (address % alignof(OverAligned) == 0);
		assertTrue (extracted.value == 7);
	}
}


void VarTest::testFailedCopyLeavesTargetEmpty()
{
	const Var source = ThrowOnCopy(true);
	Var target;
	try
	{
		target = source;
		fail ("copy must throw");
	}
	catch (RuntimeException&)
	{
	}
	assertTrue (target.isEmpty());
	assertTrue (target.type() == typeid(void));
	assertTrue (source.type() == typeid(ThrowOnCopy));

	const ThrowOnCopy value(true);
	try
	{
		target = value;
		fail ("copy must throw");
	}
	catch (RuntimeException&)
	{
	}
	assertTrue (target.isEmpty());
	assertTrue (target.type() == typeid(void));
}


void VarTest::testFailedCopyKeepsTargetValue()
{
	const Var source = ThrowOnCopy(true);
	Var target = 42;
	try
	{
		target = source;
		fail ("copy must throw");
	}
	catch (RuntimeException&)
	{
	}
	assertTrue (target.extract<int>() == 42);
}


void VarTest::testLocalStorage()
{
#ifdef POCO_NO_SOO
	constexpr bool smallIsLocal = false;
#else
	constexpr bool smallIsLocal = true;
#endif
	assertTrue (Var(1).isLocal() == smallIsLocal);
	assertTrue (Var(std::string(100, 'x')).isLocal() == smallIsLocal);
	assertTrue (Var(CopyCounter(1)).isLocal() == smallIsLocal);
	assertTrue (Var(Poco::Timestamp()).isLocal() == smallIsLocal);
	assertTrue (Var(Poco::DateTime()).isLocal() == smallIsLocal);
	assertTrue (Var(Poco::LocalDateTime()).isLocal() == smallIsLocal);
	assertTrue (Var(Poco::UUID()).isLocal() == smallIsLocal);
	assertFalse (Var(MayThrowOnMove()).isLocal());
}


void VarTest::testCopyOnlyValue()
{
	const CopyOnly value(1);
	Var var = value;
	var = CopyOnly(2);
	assertTrue (var.extract<CopyOnly>().value() == 2);

	Var constructed = CopyOnly(3);
	assertTrue (constructed.extract<CopyOnly>().value() == 3);

	Var moved(std::move(var));
	assertTrue (var.isEmpty());
	assertTrue (moved.extract<CopyOnly>().value() == 2);

	Var assigned = 1;
	assigned = std::move(moved);
	assertTrue (moved.isEmpty());
	assertTrue (assigned.extract<CopyOnly>().value() == 2);

	assigned.emplace<CopyOnly>(4);
	assertTrue (assigned.extract<CopyOnly>().value() == 4);
}


void VarTest::testMoveUsesNothrowCopy()
{
	const ThrowOnMove value(true);
	Var source = value;
#ifndef POCO_NO_SOO
	assertTrue (source.isLocal());
#endif
	Var target(std::move(source));
	assertTrue (source.isEmpty());
	assertTrue (target.extract<ThrowOnMove>().throwing());

	Var assigned = 1;
	assigned = std::move(target);
	assertTrue (target.isEmpty());
	assertTrue (assigned.extract<ThrowOnMove>().throwing());

	Var other = std::string("abc");
	assigned.swap(other);
	assertTrue (other.extract<ThrowOnMove>().throwing());
	assertTrue (assigned.extract<std::string>() == "abc");
}


void VarTest::testThrowingHolderConstructorIsNotLocal()
{
	bool throwing = false;
	Var source = LegacyValue{&throwing};
	assertFalse (source.isLocal());
	throwing = true;

	Var moved(std::move(source));
	assertTrue (source.isEmpty());
	assertTrue (moved.extract<LegacyValue>().pThrowing == &throwing);

	Var other = 1;
	moved.swap(other);
	assertTrue (other.extract<LegacyValue>().pThrowing == &throwing);
	assertTrue (moved.extract<int>() == 1);

	Var assigned = 2;
	assigned = std::move(other);
	assertTrue (other.isEmpty());
	assertTrue (assigned.extract<LegacyValue>().pThrowing == &throwing);

	Var target = 3;
	try
	{
		target = assigned;
		fail ("copy must throw");
	}
	catch (RuntimeException&)
	{
	}
	assertTrue (target.extract<int>() == 3);
}


void VarTest::testDefaultMoveToOfLocalHolder()
{
#ifdef POCO_NO_SOO
	constexpr bool smallIsLocal = false;
#else
	constexpr bool smallIsLocal = true;
#endif
	Var source = ForeignNumber{5};
	assertTrue (source.isLocal() == smallIsLocal);

	Var moved(std::move(source));
	assertTrue (source.isEmpty());
	assertTrue (moved.extract<ForeignNumber>().value == 5);

	Var other = 1;
	moved.swap(other);
	assertTrue (other.extract<ForeignNumber>().value == 5);
	assertTrue (moved.extract<int>() == 1);
}


void VarTest::testCopyAssignmentPaths()
{
	DynamicStruct members;
	members["text"] = std::string(100, 'x');
	const Var structVar = members;
	const Var intVar = 7;
	const Var textVar = std::string(100, 'y');
	const Var emptyVar;

	Var target = 1;
	target = structVar;
	assertTrue (target.isStruct());
	assertTrue (target["text"].extract<std::string>() == std::string(100, 'x'));

	target = 1;
	target = intVar;
	assertTrue (target.extract<int>() == 7);

	target = textVar;
	assertTrue (target.extract<std::string>() == std::string(100, 'y'));
	target = intVar;
	assertTrue (target.extract<int>() == 7);

	target = emptyVar;
	assertTrue (target.isEmpty());
	target = intVar;
	assertTrue (target.extract<int>() == 7);

	target = structVar;
	target = target["text"];
	assertTrue (target.extract<std::string>() == std::string(100, 'x'));
}


void VarTest::testPlaceholderMarks()
{
#ifdef POCO_NO_SOO
	constexpr bool marked = false;
#else
	constexpr bool marked = true;
#endif
	using BigValue = std::array<Poco::UInt64, 16>;

	Placeholder<VarHolder> placeholder;
	assertTrue (placeholder.holdsLeaf());
	assertTrue (placeholder.hasNothrowClone());

	placeholder.emplace<VarHolderImpl<int>, int>(1);
	assertTrue (placeholder.holdsLeaf() == marked);
	assertTrue (placeholder.hasNothrowClone() == marked);

	placeholder.emplace<VarHolderImpl<Poco::DateTime>, Poco::DateTime>(Poco::DateTime());
	assertTrue (placeholder.holdsLeaf() == marked);
	assertTrue (placeholder.hasNothrowClone() == marked);

	placeholder.emplace<VarHolderImpl<std::string>, std::string>(std::string("abc"));
	assertTrue (placeholder.holdsLeaf() == marked);
	assertFalse (placeholder.hasNothrowClone());

	placeholder.emplace<VarHolderImpl<std::vector<Var>>, std::vector<Var>>(std::vector<Var>{1});
	assertFalse (placeholder.holdsLeaf());
	assertFalse (placeholder.hasNothrowClone());

	Placeholder<VarHolder> moved;
	moved.moveFrom(placeholder);
	assertFalse (moved.holdsLeaf());
	assertTrue (placeholder.holdsLeaf());
	placeholder.emplace<VarHolderImpl<int>, int>(2);
	moved.moveFrom(placeholder);
	assertTrue (moved.holdsLeaf() == marked);
	assertTrue (moved.hasNothrowClone() == marked);
	assertTrue (placeholder.hasNothrowClone());

	Placeholder<VarHolder> heapLeaf;
	heapLeaf.emplace<VarHolderImpl<BigValue>, BigValue>(BigValue{});
	assertFalse (heapLeaf.isLocal());
	assertTrue (heapLeaf.holdsLeaf() == marked);
	assertFalse (heapLeaf.hasNothrowClone());
	Placeholder<VarHolder> heapPair;
	heapPair.emplace<VarHolderImpl<Pair<std::string>>, Pair<std::string>>(Pair<std::string>("key", 1));
	assertFalse (heapPair.isLocal());
	heapLeaf.swap(heapPair);
	assertFalse (heapLeaf.holdsLeaf());
	assertTrue (heapPair.holdsLeaf() == marked);

	heapLeaf.erase();
	assertTrue (heapLeaf.holdsLeaf());
	assertTrue (heapLeaf.hasNothrowClone());
}


void VarTest::testPlaceholderFailedEmplaceLeavesItEmpty()
{
	Placeholder<VarHolder> placeholder;
	placeholder.emplace<VarHolderImpl<int>, int>(1);
	const ThrowOnCopy throwing(true);
	try
	{
		placeholder.emplace<VarHolderImpl<ThrowOnCopy>, ThrowOnCopy>(throwing);
		fail ("construction must throw");
	}
	catch (RuntimeException&)
	{
	}
	assertTrue (placeholder.isEmpty());
	assertTrue (placeholder.content() == nullptr);
}


void VarTest::testStringAssignmentKeepsBuffer()
{
	const std::string text(100, 'x');
	Var target(std::string(200, 'a'));
	const char* pData = target.extract<std::string>().data();
	const Var source(text);
	target = source;
	assertTrue (target.extract<std::string>() == text);
	assertTrue (target.extract<std::string>().data() == pData);
	assertTrue (source.extract<std::string>() == text);

	const UTF16String utf16Text(100, u'x');
	Var utf16Target(UTF16String(200, u'a'));
	const UTF16String::value_type* pUtf16Data = utf16Target.extract<UTF16String>().data();
	const Var utf16Source(utf16Text);
	utf16Target = utf16Source;
	assertTrue (utf16Target.extract<UTF16String>() == utf16Text);
	assertTrue (utf16Target.extract<UTF16String>().data() == pUtf16Data);

	target = Var(42);
	assertTrue (target.extract<int>() == 42);
}


void VarTest::testDerivedHolderIsDestroyed()
{
	CountingIntHolder::resetDestroyed();
	{
		Placeholder<VarHolder> placeholder;
		placeholder.emplace<CountingIntHolder, int>(1);
		placeholder.emplace<CountingIntHolder, int>(2);
		assertEqual (1, CountingIntHolder::destroyed());
		Placeholder<VarHolder> moved;
		moved.moveFrom(placeholder);
		placeholder.emplace<CountingIntHolder, int>(3);
	}
	assertEqual (3, CountingIntHolder::destroyed());
}


void VarTest::testContentIsDestroyed()
{
	using SmallValue = InstanceCounter<8>;
	using LargeValue = InstanceCounter<256>;
	{
		Var small = SmallValue();
		Var large = LargeValue();
#ifndef POCO_NO_SOO
		assertTrue (small.isLocal());
#endif
		assertFalse (large.isLocal());
		assertEqual (1, SmallValue::instances());
		assertEqual (1, LargeValue::instances());

		Var movedSmall(std::move(small));
		Var movedLarge(std::move(large));
		assertEqual (1, SmallValue::instances());
		assertEqual (1, LargeValue::instances());

		movedSmall.swap(movedLarge);
		Var number = 1;
		number.swap(movedLarge);
		assertEqual (1, SmallValue::instances());
		assertEqual (1, LargeValue::instances());

		movedSmall = 2;
		assertEqual (0, LargeValue::instances());
		number = std::move(movedSmall);
		assertEqual (0, SmallValue::instances());

		small = SmallValue();
		large = LargeValue();
		assertEqual (1, SmallValue::instances());
		assertEqual (1, LargeValue::instances());
		large = std::move(small);
		assertEqual (1, SmallValue::instances());
		assertEqual (0, LargeValue::instances());
	}
	assertEqual (0, SmallValue::instances());
	assertEqual (0, LargeValue::instances());
}


void VarTest::testConvertibleRvalueUsesConversion()
{
	const Var var = ConvertsToVar();
	assertTrue (var.type() == typeid(int));
	assertTrue (var.extract<int>() == 7);
}


void VarTest::testMoveDoesNotCopy()
{
	Pair<std::string> pair("key", CopyCounter(4));
	CopyCounter::resetCopies();

	std::vector<Var> values;
	for (int i = 0; i < 100; ++i) values.emplace_back(CopyCounter(i));
	assertTrue (values.back().extract<CopyCounter>().value() == 99);

	Var user = CopyCounter(1);
	Var movedUser(std::move(user));
	assertTrue (movedUser.extract<CopyCounter>().value() == 1);

	DynamicStruct members;
	members["counter"] = CopyCounter(2);
	Var structVar(std::move(members));
	Var movedStruct(std::move(structVar));
	assertTrue (movedStruct["counter"].extract<CopyCounter>().value() == 2);

	std::vector<Var> elements;
	elements.emplace_back(CopyCounter(3));
	Var vectorVar(std::move(elements));
	Var movedVector(std::move(vectorVar));
	assertTrue (movedVector[0].extract<CopyCounter>().value() == 3);

	Var pairVar(std::move(pair));
	Var movedPair(std::move(pairVar));
	assertTrue (movedPair.extract<Pair<std::string>>().second().extract<CopyCounter>().value() == 4);
	assertTrue (CopyCounter::copies() == 0);

	const std::string text(100, 'x');
	Var textVar = text;
	const char* pData = textVar.extract<std::string>().data();
	Var movedText(std::move(textVar));
	assertTrue (movedText.extract<std::string>().data() == pData);
	movedText = std::move(movedUser);
	assertTrue (movedText.extract<CopyCounter>().value() == 1);
	assertTrue (CopyCounter::copies() == 0);
}


void VarTest::testMoveKeepsValue()
{
	enum class Color
	{
		RED,
		GREEN
	};

	DynamicStruct dynamicStruct;
	dynamicStruct["text"] = std::string(100, 'x');
	dynamicStruct["number"] = 1;
	OrderedDynamicStruct orderedStruct;
	orderedStruct["text"] = std::string(100, 'x');
	orderedStruct["number"] = 1;

	checkMoveKeepsValue(42);
	checkMoveKeepsValue(2.5);
	checkMoveKeepsValue(true);
	checkMoveKeepsValue('a');
	checkMoveKeepsValue(Poco::Int64(-64));
	checkMoveKeepsValue(Poco::UInt64(64));
	checkMoveKeepsValue(Poco::Timestamp(1000000));
	checkMoveKeepsValue(Poco::LocalDateTime(2026, 11, 25, 12, 30, 15));
	checkMoveKeepsValue(std::string("abc"));
	checkMoveKeepsValue(std::string(100, 'x'));
	checkMoveKeepsValue(Poco::UUID("f81d4fae-7dec-11d0-a765-00a0c91e6bf6"));
	checkMoveKeepsValue(Poco::DateTime(2026, 11, 25, 12, 30, 15));
	checkMoveKeepsValue(std::vector<Var>{std::string(100, 'x'), 1});
	checkMoveKeepsValue(dynamicStruct);
	checkMoveKeepsValue(orderedStruct);
	checkMoveKeepsValue(Pair<std::string>("key", std::string(100, 'x')));
	checkMoveKeepsValue(Color::GREEN);
	checkMoveKeepsValue(CopyCounter(5));
}


void VarTest::testStorageSize()
{
#if !defined(POCO_NO_SOO) && POCO_SMALL_OBJECT_SIZE == 64
	// With the default buffer size, the type id byte fits into the padding behind the tag byte.
	constexpr std::size_t alignment = alignof(std::max_align_t);
	constexpr std::size_t expectedSize = (POCO_SMALL_OBJECT_SIZE + 1 + alignment - 1) / alignment * alignment;
	assertEqual (expectedSize, sizeof(Placeholder<VarHolder>));
	assertEqual (expectedSize, sizeof(Var));
#endif
}


void VarTest::testExtractPredefinedTypes()
{
	using OrderedIntStruct = Struct<int, OrderedMap<int, Var>, OrderedSet<int>>;

	checkExtractAndConvert(true);
	checkExtractAndConvert('a');
	checkExtractAndConvert(Poco::Int8(-8));
	checkExtractAndConvert(Poco::UInt8(8));
	checkExtractAndConvert(Poco::Int16(-16));
	checkExtractAndConvert(Poco::UInt16(16));
	checkExtractAndConvert(Poco::Int32(-32));
	checkExtractAndConvert(Poco::UInt32(32));
	checkExtractAndConvert(Poco::Int64(-64));
	checkExtractAndConvert(Poco::UInt64(64));
	checkExtractAndConvert(-1L);
	checkExtractAndConvert(1UL);
	checkExtractAndConvert(-2LL);
	checkExtractAndConvert(2ULL);
	checkExtractAndConvert(1.5f);
	checkExtractAndConvert(2.5);
	checkExtractAndConvert(std::string("abc"));
	checkExtractAndConvert(UTF16String(3, u'x'));
	checkExtractAndConvert(Poco::DateTime(2026, 11, 26, 12, 30, 15));
	checkExtractAndConvert(Poco::LocalDateTime(2026, 11, 26, 12, 30, 15));
	checkExtractAndConvert(Poco::Timestamp(1000000));
	checkExtractAndConvert(Poco::UUID("f81d4fae-7dec-11d0-a765-00a0c91e6bf6"));

	const std::vector<Var> vector{1, std::string("abc")};
	Var vectorVar = vector;
	assertTrue (vectorVar.extract<std::vector<Var>>() == vector);
	assertTrue (vectorVar[1] == "abc");

	const std::list<Var> list{1, std::string("abc")};
	Var listVar = list;
	assertTrue (listVar.extract<std::list<Var>>() == list);
	assertTrue (listVar[1] == "abc");

	const std::deque<Var> deque{1, std::string("abc")};
	Var dequeVar = deque;
	assertTrue (dequeVar.extract<std::deque<Var>>() == deque);
	assertTrue (dequeVar[1] == "abc");

	DynamicStruct dynamicStruct;
	dynamicStruct["a"] = 1;
	Var dynamicStructVar = dynamicStruct;
	assertTrue (dynamicStructVar.extract<DynamicStruct>()["a"] == 1);
	assertTrue (dynamicStructVar["a"] == 1);

	OrderedDynamicStruct orderedStruct;
	orderedStruct["a"] = 2;
	Var orderedStructVar = orderedStruct;
	assertTrue (orderedStructVar.extract<OrderedDynamicStruct>()["a"] == 2);
	assertTrue (orderedStructVar["a"] == 2);

	Struct<int> intStruct;
	intStruct[1] = 3;
	Var intStructVar = intStruct;
	assertTrue (intStructVar.extract<Struct<int>>()[1] == 3);
	assertTrue (intStructVar[1] == 3);

	OrderedIntStruct orderedIntStruct;
	orderedIntStruct[1] = 4;
	Var orderedIntStructVar = orderedIntStruct;
	assertTrue (orderedIntStructVar.extract<OrderedIntStruct>()[1] == 4);
	assertTrue (orderedIntStructVar[1] == 4);
}


void VarTest::testExtractRejectsSimilarTypes()
{
	using OrderedIntStruct = Struct<int, OrderedMap<int, Var>, OrderedSet<int>>;

	checkExtractFails<long>(Var(1));
	checkExtractFails<int>(Var(1L));
	if constexpr (!std::is_same_v<Poco::Int64, long>)
	{
		checkExtractFails<long>(Var(Poco::Int64(1)));
		checkExtractFails<Poco::Int64>(Var(1L));
	}
	if constexpr (!std::is_same_v<Poco::Int64, long long>)
	{
		checkExtractFails<long long>(Var(Poco::Int64(1)));
		checkExtractFails<Poco::Int64>(Var(1LL));
	}
	checkExtractFails<unsigned>(Var(1));
	checkExtractFails<Poco::Int8>(Var('a'));
	checkExtractFails<Poco::UInt8>(Var('a'));
	checkExtractFails<char>(Var(Poco::Int8(1)));
	checkExtractFails<Poco::UInt8>(Var(Poco::Int8(1)));
	checkExtractFails<char>(Var(Poco::UInt8(1)));
	checkExtractFails<Poco::Int8>(Var(Poco::UInt8(1)));
	checkExtractFails<UTF16String>(Var(std::string("abc")));
	checkExtractFails<std::string>(Var(UTF16String(3, u'x')));
	checkExtractFails<std::list<Var>>(Var(std::vector<Var>{1}));
	checkExtractFails<std::vector<Var>>(Var(std::list<Var>{1}));
	checkExtractFails<OrderedDynamicStruct>(Var(DynamicStruct()));
	checkExtractFails<DynamicStruct>(Var(OrderedDynamicStruct()));
	checkExtractFails<DynamicStruct>(Var(Struct<int>()));
	checkExtractFails<Struct<int>>(Var(DynamicStruct()));
	checkExtractFails<Struct<int>>(Var(OrderedIntStruct()));

	assertTrue (Var(1).convert<long>() == 1);
	assertTrue (Var('a').convert<Poco::Int8>() == 'a');
}


void VarTest::testExtractTypeWithoutTypeId()
{
	const Var var = CopyCounter(3);
	assertTrue (var.extract<CopyCounter>().value() == 3);
	checkExtractFails<int>(var);
	checkExtractFails<CopyCounter>(Var(3));

	const Var pair = Pair<std::string>("key", 1);
	assertTrue (pair.extract<Pair<std::string>>().first() == "key");
	checkExtractFails<Pair<int>>(pair);
}


void VarTest::testDerivedHolderHasTypeIdOfBase()
{
	Placeholder<VarHolder> placeholder;
	placeholder.emplace<CountingIntHolder, int>(5);
	assertTrue ((placeholder.typeId() == Placeholder<VarHolder>::holderTypeId<VarHolderImpl<int>, int>()));
	assertTrue (placeholder.content()->type() == typeid(int));
	assertTrue (static_cast<VarHolderImpl<int>*>(placeholder.content())->value() == 5);
}


void VarTest::testPlaceholderTypeId()
{
	using OrderedIntStruct = Struct<int, OrderedMap<int, Var>, OrderedSet<int>>;
	constexpr unsigned char otherId = Poco::Impl::TYPE_ID_OTHER;
	constexpr unsigned char intId = Placeholder<VarHolder>::holderTypeId<VarHolderImpl<int>, int>();
	constexpr unsigned char stringId = Placeholder<VarHolder>::holderTypeId<VarHolderImpl<std::string>, std::string>();
	constexpr unsigned char uuidId = Placeholder<VarHolder>::holderTypeId<VarHolderImpl<Poco::UUID>, Poco::UUID>();
	constexpr unsigned char orderedStructId = Placeholder<VarHolder>::holderTypeId<VarHolderImpl<OrderedDynamicStruct>, OrderedDynamicStruct>();
	constexpr unsigned char orderedIntStructId = Placeholder<VarHolder>::holderTypeId<VarHolderImpl<OrderedIntStruct>, OrderedIntStruct>();

	Placeholder<VarHolder> placeholder;
	assertTrue (placeholder.typeId() == otherId);
	placeholder.emplace<VarHolderImpl<int>, int>(1);
	assertTrue (placeholder.typeId() == intId);
	placeholder.emplace<VarHolderImpl<std::string>, std::string>(std::string("abc"));
	assertTrue (placeholder.typeId() == stringId);
	placeholder.emplace<VarHolderImpl<CopyCounter>, CopyCounter>(CopyCounter(1));
	assertTrue (placeholder.typeId() == otherId);
	placeholder.emplace<VarHolderImpl<Poco::UUID>, Poco::UUID>(Poco::UUID());
	assertTrue (placeholder.typeId() == uuidId);

	Placeholder<VarHolder> moved;
	moved.moveFrom(placeholder);
	assertTrue (moved.typeId() == uuidId);
	assertTrue (placeholder.typeId() == otherId);

	Placeholder<VarHolder> heapStruct;
	heapStruct.emplace<VarHolderImpl<OrderedDynamicStruct>, OrderedDynamicStruct>(OrderedDynamicStruct());
	Placeholder<VarHolder> heapIntStruct;
	heapIntStruct.emplace<VarHolderImpl<OrderedIntStruct>, OrderedIntStruct>(OrderedIntStruct());
	assertFalse (heapStruct.isLocal());
	assertFalse (heapIntStruct.isLocal());
	heapStruct.swap(heapIntStruct);
	assertTrue (heapStruct.typeId() == orderedIntStructId);
	assertTrue (heapIntStruct.typeId() == orderedStructId);

	moved.moveFrom(heapStruct);
	assertTrue (moved.typeId() == orderedIntStructId);
	assertTrue (heapStruct.typeId() == otherId);

	moved.erase();
	assertTrue (moved.typeId() == otherId);
}


void VarTest::testTypeIdsAreDistinct()
{
#ifndef POCO_NO_SOO
	using ValueTypes = Poco::Dynamic::Impl::VarValueTypes;
	assertTrue (hasTypeIdOneAboveIndex<ValueTypes>(std::make_index_sequence<ValueTypes::length>()));
#endif

	using Int64Fundamental = std::conditional_t<std::is_same_v<Poco::Int64, long>, long, long long>;
	static_assert(std::is_same_v<Poco::Int64, Int64Fundamental>);
	assertTrue ((Placeholder<VarHolder>::holderTypeId<VarHolderImpl<Poco::Int64>, Poco::Int64>() ==
		Placeholder<VarHolder>::holderTypeId<VarHolderImpl<Int64Fundamental>, Int64Fundamental>()));
	assertTrue ((Placeholder<VarHolder>::holderTypeId<VarHolderImpl<Poco::Int8>, Poco::Int8>() ==
		Placeholder<VarHolder>::holderTypeId<VarHolderImpl<signed char>, signed char>()));
	assertTrue (Var(Poco::Int64(1)).extract<Int64Fundamental>() == 1);
	assertTrue (Var(static_cast<Int64Fundamental>(2)).extract<Poco::Int64>() == 2);
}


void VarTest::testDerivedHolderDoesNotInheritTypeId()
{
	checkExtractFails<ExtendedStruct>(Var(DynamicStruct()));

	ExtendedStruct extended;
	extended["a"] = 1;
	const Var extendedVar = extended;
	assertTrue (extendedVar.extract<ExtendedStruct>().extra() == 42);
	assertTrue (extendedVar.extract<ExtendedStruct>()["a"] == 1);
	checkExtractFails<DynamicStruct>(extendedVar);
}


void VarTest::testLongConvertsAtItsWidth()
{
	if constexpr (sizeof(long) == sizeof(Poco::Int64))
	{
		const long big = std::numeric_limits<long>::max();
		try { (void) Var(big).convert<Poco::Int32>(); fail("must throw"); }
		catch (RangeException&) {}
		long converted = 0;
		Var(big).convert(converted);
		assertTrue (converted == big);
		assertTrue (Var(std::numeric_limits<Poco::Int64>::max()).convert<long>() == big);
		unsigned long convertedUnsigned = 0;
		Var(std::numeric_limits<Poco::UInt64>::max()).convert(convertedUnsigned);
		assertTrue (convertedUnsigned == std::numeric_limits<unsigned long>::max());
		assertTrue (Var(big).convert<Timestamp>() == Timestamp(std::numeric_limits<Poco::Int64>::max()));
	}
	else
	{
		try { (void) Var(Poco::Int64(5000000000LL)).convert<long>(); fail("must throw"); }
		catch (RangeException&) {}
		assertTrue (Var(Poco::Int64(-7)).convert<long>() == -7);
	}
	assertTrue (Var(1700000000000000LL).convert<Timestamp>() == Timestamp(1700000000000000LL));
	assertTrue (Var(1700000000000000ULL).convert<DateTime>() == DateTime(Timestamp(1700000000000000LL)));
}


void VarTest::testIntegerToFloatingPointIsExact()
{
	try { (void) Var(Poco::Int32(16777217)).convert<float>(); fail("must throw"); }
	catch (RangeException&) {}
	try { (void) Var(Poco::Int64(9007199254740993LL)).convert<double>(); fail("must throw"); }
	catch (RangeException&) {}
	try { (void) Var(std::numeric_limits<Poco::Int64>::max()).convert<double>(); fail("must throw"); }
	catch (RangeException&) {}
	try { (void) Var(std::numeric_limits<Poco::UInt64>::max()).convert<float>(); fail("must throw"); }
	catch (RangeException&) {}

	assertTrue (Var(Poco::Int32(1 << 30)).convert<float>() == 1073741824.0f);
	assertTrue (Var(Poco::Int64(1000000000000000000LL)).convert<double>() == 1e18);
	assertTrue (Var(std::numeric_limits<Poco::Int64>::min()).convert<double>() == -9223372036854775808.0);
	assertTrue (Var(Poco::UInt32(16777216)).convert<float>() == 16777216.0f);
}


void VarTest::testStringToTimeUsesZoneOffset()
{
	const Var str(std::string("2024-01-01T10:00:00+02:00"));
	assertTrue (str.convert<Timestamp>() == DateTime(2024, 1, 1, 8).timestamp());
	assertTrue (str.convert<DateTime>() == DateTime(2024, 1, 1, 8));
	const LocalDateTime local = str.convert<LocalDateTime>();
	assertEqual (7200, local.tzd());
	assertEqual (10, local.hour());
	assertTrue (local.utc() == DateTime(2024, 1, 1, 8));

	const Var utf16(UnicodeConverter::to<UTF16String>(std::string("2024-01-01T10:00:00-01:30")));
	assertTrue (utf16.convert<DateTime>() == DateTime(2024, 1, 1, 11, 30));
	assertTrue (utf16.convert<Timestamp>() == DateTime(2024, 1, 1, 11, 30).timestamp());
}


void VarTest::testEmptyUTF16StringIsFalse()
{
	assertTrue (!Var(UTF16String()).convert<bool>());
	assertTrue (!Var(UnicodeConverter::to<UTF16String>(std::string("false"))).convert<bool>());
	assertTrue (Var(UnicodeConverter::to<UTF16String>(std::string("x"))).convert<bool>());
}


void VarTest::testEpochMicrosecondsOutsideDateTimeRange()
{
	const DateTime firstDateTime(0, 1, 1);
	const DateTime lastDateTime(9999, 12, 31, 23, 59, 59, 999, 999);
	const Poco::Int64 first = firstDateTime.timestamp().epochMicroseconds();
	const Poco::Int64 last = lastDateTime.timestamp().epochMicroseconds();
	assertTrue (Var(first).convert<DateTime>() == firstDateTime);
	assertTrue (Var(last).convert<DateTime>() == lastDateTime);
	// Windows cannot determine the local time zone of a time before 1970.
	const DateTime laterDateTime(2000, 1, 1);
	assertTrue (Var(laterDateTime.timestamp().epochMicroseconds()).convert<LocalDateTime>().utc() == laterDateTime);

	for (const Poco::Int64 outside: {first - 1, last + 1, Poco::Int64(400000000000000000LL),
		std::numeric_limits<Poco::Int64>::max(), std::numeric_limits<Poco::Int64>::min()})
	{
		try { (void) Var(outside).convert<DateTime>(); fail("must throw"); }
		catch (RangeException&) {}
		try { (void) Var(outside).convert<LocalDateTime>(); fail("must throw"); }
		catch (RangeException&) {}
	}

	assertTrue (Var(std::numeric_limits<Poco::Int64>::max()).convert<Timestamp>() == Timestamp(std::numeric_limits<Poco::Int64>::max()));
	try { (void) Var(std::numeric_limits<Poco::UInt64>::max()).convert<Timestamp>(); fail("must throw"); }
	catch (RangeException&) {}
}


void VarTest::testEveryIntegerTypeConvertsToTimeValues()
{
	assertTrue (Var(Poco::Int8(-5)).convert<Timestamp>() == Timestamp(-5));
	assertTrue (Var(Poco::UInt8(200)).convert<Timestamp>() == Timestamp(200));
	assertTrue (Var(Poco::Int16(-1000)).convert<Timestamp>() == Timestamp(-1000));
	assertTrue (Var(Poco::UInt16(60000)).convert<DateTime>() == DateTime(Timestamp(60000)));
	assertTrue (Var(Poco::Int32(-2000000000)).convert<DateTime>() == DateTime(Timestamp(-2000000000)));
	assertTrue (Var(Poco::UInt32(4000000000U)).convert<Timestamp>() == Timestamp(4000000000LL));
	assertTrue (Var(Poco::UInt32(4000000000U)).convert<LocalDateTime>().utc() == DateTime(Timestamp(4000000000LL)));
	assertTrue (Var(static_cast<short>(7)).convert<Timestamp>() == Timestamp(7));
	assertTrue (Var(7U).convert<Timestamp>() == Timestamp(7));
	assertTrue (Var(7L).convert<DateTime>() == DateTime(Timestamp(7)));
	assertTrue (Var(7UL).convert<Timestamp>() == Timestamp(7));

	assertTrue (throws<BadCastException>([] { return Var('a').convert<Timestamp>(); }));
	assertTrue (throws<BadCastException>([] { return Var(true).convert<Timestamp>(); }));
	assertTrue (throws<BadCastException>([] { return Var(true).convert<DateTime>(); }));
	assertTrue (throws<BadCastException>([] { return Var(1.5).convert<Timestamp>(); }));
}


void VarTest::testNegativeEpochToUnsigned()
{
	try { (void) Var(Timestamp(-1)).convert<Poco::UInt64>(); fail("must throw"); }
	catch (RangeException&) {}
	try { (void) Var(DateTime(1969, 12, 31)).convert<Poco::UInt64>(); fail("must throw"); }
	catch (RangeException&) {}
	try { (void) Var(LocalDateTime(0, DateTime(1969, 12, 31))).convert<unsigned long long>(); fail("must throw"); }
	catch (RangeException&) {}

	assertTrue (Var(Timestamp(-1)).convert<Poco::Int64>() == -1);
	assertTrue (Var(Timestamp(5)).convert<Poco::UInt64>() == 5);
}


void VarTest::testIsArrayOnlyForContainers()
{
	assertTrue (!Var(1.0L).isArray());
	assertTrue (!Var(Number::SMALL).isArray());
	assertTrue (!Var(Dummy(1)).isArray());
	assertTrue (!Var(Poco::UUID()).isArray());
	assertTrue (Var(std::vector<Var>()).isArray());
	assertTrue (Var(std::list<Var>()).isArray());
	assertTrue (Var(std::deque<Var>()).isArray());
}


void VarTest::testCharConvertsAsUnsignedByte()
{
	const Var high('\xff');
	assertTrue (high.convert<Poco::Int16>() == 255);
	assertTrue (high.convert<Poco::Int64>() == 255);
	assertTrue (high.convert<long long>() == 255);
	assertTrue (high.convert<unsigned long long>() == 255);
	assertTrue (high.convert<float>() == 255.0f);
	assertTrue (high.convert<double>() == 255.0);
	try { (void) high.convert<Poco::Int8>(); fail("must throw"); }
	catch (RangeException&) {}

	assertTrue (Var(255).convert<char>() == '\xff');
	assertTrue (Var(Poco::UInt8(200)).convert<char>() == '\xc8');
	assertTrue (Var(255.5).convert<char>() == '\xff');
	try { (void) Var(Poco::Int8(-1)).convert<char>(); fail("must throw"); }
	catch (RangeException&) {}
	try { (void) Var(Poco::Int16(-1)).convert<char>(); fail("must throw"); }
	catch (RangeException&) {}
	try { (void) Var(256).convert<char>(); fail("must throw"); }
	catch (RangeException&) {}
	assertTrue (Var(-0.5).convert<char>() == '\0');
	try { (void) Var(-1.0).convert<char>(); fail("must throw"); }
	catch (RangeException&) {}
}


void VarTest::testNumbersConvertToUTF16String()
{
	const UTF16String expected = UnicodeConverter::to<UTF16String>(std::string("42"));
	assertTrue (Var(42).convert<UTF16String>() == expected);
	assertTrue (Var(Poco::UInt8(42)).convert<UTF16String>() == expected);
	assertTrue (Var(Poco::Int64(42)).convert<UTF16String>() == expected);
	assertTrue (Var(Poco::UInt64(42)).convert<UTF16String>() == expected);
	assertTrue (Var(42L).convert<UTF16String>() == expected);
	assertTrue (Var(42.0).convert<UTF16String>() == expected);
	assertTrue (Var(1.5f).convert<UTF16String>() == UnicodeConverter::to<UTF16String>(std::string("1.5")));
	assertTrue (Var(Number::SMALL).convert<UTF16String>() == UnicodeConverter::to<UTF16String>(std::string("32")));
}


void VarTest::testUUIDConvertsToUUID()
{
	const Poco::UUID uuid("6ba7b810-9dad-11d1-80b4-00c04fd430c8");
	Poco::UUID converted;
	Var(uuid).convert(converted);
	assertTrue (converted == uuid);
}


void VarTest::testTimeValuesKeepFractionalSeconds()
{
	assertTrue (Var(std::string("2024-01-01T10:00:00.750Z")).convert<Timestamp>() == DateTime(2024, 1, 1, 10, 0, 0, 750).timestamp());
	assertTrue (Var(std::string("2024-01-01T10:00:00.000250+01:00")).convert<DateTime>() == DateTime(2024, 1, 1, 9, 0, 0, 0, 250));

	assertEqual (std::string("1970-01-01T00:00:01.500000Z"), Var(Timestamp(1500000)).convert<std::string>());
	assertEqual (std::string("1970-01-01T00:00:01Z"), Var(Timestamp(1000000)).convert<std::string>());
	assertEqual (std::string("1969-12-31T23:59:59.999999Z"), Var(Timestamp(-1)).convert<std::string>());
	assertEqual (std::string("2024-01-02T03:04:05.000006Z"), Var(DateTime(2024, 1, 2, 3, 4, 5, 0, 6)).convert<std::string>());
	assertEqual (std::string("2024-01-02T03:04:05Z"), Var(DateTime(2024, 1, 2, 3, 4, 5)).convert<std::string>());

	const LocalDateTime local(3600, 2024, 1, 2, 3, 4, 5, 678, 0);
	const std::string localText = Var(local).convert<std::string>();
	assertEqual (std::string("2024-01-02T03:04:05.678000+01:00"), localText);
	const LocalDateTime parsed = Var(localText).convert<LocalDateTime>();
	assertTrue (parsed == local);
	assertEqual (3600, parsed.tzd());
}


void VarTest::testBoolIsNotNumeric()
{
	const Var flag(true);
	assertTrue (flag.isBoolean());
	assertTrue (!flag.isInteger());
	assertTrue (!flag.isSigned());
	assertTrue (!flag.isNumeric());

	assertTrue (flag.convert<int>() == 1);
	assertTrue (Var(false).convert<double>() == 0.0);
	assertTrue (Var(2).convert<bool>());
	assertTrue (!Var(0.0).convert<bool>());
	assertTrue (Var(-0.5).convert<bool>());
}


void VarTest::testStringToNumberIsConsistent()
{
	const Var separated(std::string("1,5"));
	assertTrue (separated.convert<Poco::Int8>() == 15);
	assertTrue (separated.convert<Poco::Int64>() == 15);
	assertTrue (separated.convert<Poco::UInt8>() == 15);
	assertTrue (separated.convert<Poco::UInt64>() == 15);
	assertTrue (separated.convert<long>() == 15);
	assertTrue (separated.convert<unsigned long>() == 15);
	assertTrue (separated.convert<float>() == 15.0f);
	assertTrue (separated.convert<double>() == 15.0);
	assertTrue (Var(UnicodeConverter::to<UTF16String>(std::string("1,5"))).convert<Poco::Int64>() == 15);

	const Var big(std::string("5000000000"));
	assertTrue (big.convert<Poco::Int64>() == 5000000000LL);
	assertTrue (big.convert<Poco::UInt64>() == 5000000000ULL);
	assertTrue (big.convert<double>() == 5e9);
	if constexpr (sizeof(long) == sizeof(Poco::Int64))
	{
		assertTrue (Poco::Int64(big.convert<long>()) == 5000000000LL);
		assertTrue (Poco::UInt64(big.convert<unsigned long>()) == 5000000000ULL);
	}
	try { (void) Var(std::string("300")).convert<Poco::Int8>(); fail("must throw"); }
	catch (RangeException&) {}

	// NumberParser skips leading and trailing white space in every number.
	assertTrue (Var(std::string(" 7")).convert<Poco::Int64>() == 7);
	assertTrue (Var(std::string("7 ")).convert<double>() == 7.0);
	assertTrue (Var(std::string("7 ")).convert<Poco::Int64>() == 7);
	assertTrue (Var(std::string(" 7 ")).convert<Poco::UInt8>() == 7);
}


void VarTest::testStringToIntegerRange()
{
	assertTrue (Var(std::string("127")).convert<Poco::Int8>() == 127);
	assertTrue (Var(std::string("-128")).convert<Poco::Int8>() == -128);
	assertTrue (Var(std::string("2147483647")).convert<Poco::Int32>() == 2147483647);
	assertTrue (Var(std::string("-2147483648")).convert<Poco::Int32>() == std::numeric_limits<Poco::Int32>::min());
	assertTrue (Var(std::string("9223372036854775807")).convert<Poco::Int64>() == std::numeric_limits<Poco::Int64>::max());
	assertTrue (Var(std::string("-9223372036854775808")).convert<Poco::Int64>() == std::numeric_limits<Poco::Int64>::min());
	assertTrue (Var(std::string("18446744073709551615")).convert<Poco::UInt64>() == std::numeric_limits<Poco::UInt64>::max());
	assertTrue (Var(std::string("255")).convert<Poco::UInt8>() == 255);
	assertTrue (Var(std::string("-0")).convert<Poco::UInt8>() == 0);
	assertTrue (Var(std::string(" -0,000 ")).convert<Poco::UInt8>() == 0);
	assertTrue (Var(std::string("-0")).convert<Poco::UInt64>() == 0);
	assertTrue (Var(std::string("\t-0 ")).convert<Poco::UInt64>() == 0);

	assertTrue (throws<RangeException>([] { return Var(std::string("128")).convert<Poco::Int8>(); }));
	assertTrue (throws<RangeException>([] { return Var(std::string("-129")).convert<Poco::Int8>(); }));
	assertTrue (throws<RangeException>([] { return Var(std::string("2147483648")).convert<Poco::Int32>(); }));
	assertTrue (throws<RangeException>([] { return Var(std::string("-2147483649")).convert<Poco::Int32>(); }));
	assertTrue (throws<RangeException>([] { return Var(std::string("5000000000")).convert<Poco::Int32>(); }));
	assertTrue (throws<RangeException>([] { return Var(std::string("9223372036854775808")).convert<Poco::Int64>(); }));
	assertTrue (throws<RangeException>([] { return Var(std::string("-9223372036854775809")).convert<Poco::Int64>(); }));
	assertTrue (throws<RangeException>([] { return Var(std::string("99999999999999999999")).convert<Poco::Int64>(); }));
	assertTrue (throws<RangeException>([] { return Var(std::string(" 99,999,999,999,999,999,999 ")).convert<Poco::Int64>(); }));
	assertTrue (throws<RangeException>([] { return Var(std::string("18446744073709551616")).convert<Poco::UInt64>(); }));
	assertTrue (throws<RangeException>([] { return Var(std::string("-1")).convert<Poco::UInt64>(); }));
	assertTrue (throws<RangeException>([] { return Var(std::string("-1")).convert<Poco::UInt8>(); }));
	assertTrue (throws<RangeException>([] { return Var(std::string("-99999999999999999999")).convert<Poco::UInt64>(); }));
	assertTrue (throws<RangeException>([] { return Var(std::string("256")).convert<Poco::UInt8>(); }));

	for (const std::string text: {"1.5", "abc", "", " ", "-", "+", "1f", "1 2", "--1", "0x10", ",5", "-,5", ",99999999999999999999"})
	{
		const Var value(text);
		if (!throws<SyntaxException>([&] { return value.convert<Poco::Int32>(); }))
			failmsg("must throw SyntaxException: '" + text + "'");
		if (!throws<SyntaxException>([&] { return value.convert<Poco::UInt64>(); }))
			failmsg("must throw SyntaxException: '" + text + "'");
	}
}


void VarTest::testInfinityConvertsToFloat()
{
	const double inf = std::numeric_limits<double>::infinity();
	assertTrue (Var(inf).convert<float>() == std::numeric_limits<float>::infinity());
	assertTrue (Var(-inf).convert<float>() == -std::numeric_limits<float>::infinity());
	assertTrue (std::isnan(Var(std::numeric_limits<double>::quiet_NaN()).convert<float>()));
	assertTrue (Var(std::numeric_limits<long double>::infinity()).convert<double>() == inf);
	try { (void) Var(std::numeric_limits<double>::max()).convert<float>(); fail("must throw"); }
	catch (RangeException&) {}
}


void VarTest::testEnumConvertsAsUnderlyingType()
{
	const Var big(Number::BIG);
	try { (void) big.convert<char>(); fail("must throw"); }
	catch (RangeException&) {}
	try { (void) big.convert<Poco::Int8>(); fail("must throw"); }
	catch (RangeException&) {}
	assertTrue (big.convert<Poco::Int16>() == 300);
	assertTrue (big.convert<float>() == 300.0f);
	assertTrue (big.convert<double>() == 300.0);
	assertTrue (big.isInteger());
	assertTrue (big.isSigned());

	try { (void) Var(Number::INEXACT_IN_FLOAT).convert<float>(); fail("must throw"); }
	catch (RangeException&) {}
	assertTrue (Var(Number::INEXACT_IN_FLOAT).convert<double>() == 16777217.0);

	const Var letter(Letter::HIGH);
	assertTrue (letter.convert<Poco::Int32>() == 0xe9);
	assertTrue (letter.convert<std::string>() == "233");
	assertTrue (!letter.isSigned());
	assertTrue (Var(Letter::A).convert<char>() == 'A');
	assertTrue (Var(Number::MINUS_ONE).convert<std::string>() == "-1");
}


void VarTest::testLongDouble()
{
	const Var value(1.5L);
	assertTrue (value.isNumeric());
	assertTrue (value.isSigned());
	assertTrue (!value.isInteger());
	assertTrue (value.extract<long double>() == 1.5L);
	assertTrue (value.convert<double>() == 1.5);
	assertTrue (value.convert<Poco::Int32>() == 1);
	assertEqual (std::string("1.5"), value.convert<std::string>());
	if constexpr (std::numeric_limits<long double>::max_exponent > std::numeric_limits<double>::max_exponent)
	{
		try { (void) Var(std::numeric_limits<long double>::max()).convert<double>(); fail("must throw"); }
		catch (RangeException&) {}
	}
}


void VarTest::testLongDoubleToString()
{
	const long double third = 1.0L / 3;
	const long double max = std::numeric_limits<long double>::max();
	assertEqual (std::string("0.1"), Var(0.1L).convert<std::string>());
	assertEqual (std::string("0.1"), Var::toString(Var(0.1L)));
	assertEqual (std::string("0"), Var::toString(Var(-0.0L)));
	// The notation is that of a double of the same magnitude.
	assertEqual (NumberFormatter::format(1e-5), Var(1e-5L).convert<std::string>());
	assertEqual (NumberFormatter::format(1e21), Var(1e21L).convert<std::string>());
	assertEqual (NumberFormatter::format(1e22), Var::toString(Var(1e22L)));
#ifdef POCO_HAS_LONG_DOUBLE_CHARCONV
	if constexpr (std::numeric_limits<long double>::digits > std::numeric_limits<double>::digits)
	{
		if constexpr (std::numeric_limits<long double>::max_exponent10 > 400)
		{
			// Parsed at run time, as the literal would be out of range where long double is double.
			assertEqual (std::string("1e+400"), Var(std::strtold("1e400", nullptr)).convert<std::string>());
			assertEqual (std::string("-1.5e-400"), Var::toString(Var(std::strtold("-1.5e-400", nullptr))));
		}
		// The digits convert back to the same long double, also outside the range of double.
		for (const long double number: {third, -third, max, std::numeric_limits<long double>::denorm_min()})
		{
			const std::string text = Var(number).convert<std::string>();
			assertEqual (text, Var::toString(Var(number)));
			char* pEnd = nullptr;
			const long double parsed = std::strtold(text.c_str(), &pEnd);
			assertTrue (pEnd == text.c_str() + text.size());
			assertTrue (parsed == number);
		}
		return;
	}
#endif
	// Elsewhere a long double is converted through double.
	assertEqual (NumberFormatter::format(static_cast<double>(third)), Var(third).convert<std::string>());
	assertEqual (NumberFormatter::format(static_cast<double>(third)), Var::toString(Var(third)));
	if constexpr (std::numeric_limits<long double>::max_exponent > std::numeric_limits<double>::max_exponent)
	{
		assertTrue (throws<RangeException>([max] { return Var(max).convert<std::string>(); }));
		assertTrue (throws<RangeException>([max] { return Var::toString(Var(max)); }));
	}
	else
	{
		assertEqual (NumberFormatter::format(static_cast<double>(max)), Var(max).convert<std::string>());
	}
}


void VarTest::testNumericConversionBoundaries()
{
	std::vector<std::string> errors;
	checkConversionsFrom<signed char>(errors);
	checkConversionsFrom<unsigned char>(errors);
	checkConversionsFrom<short>(errors);
	checkConversionsFrom<unsigned short>(errors);
	checkConversionsFrom<int>(errors);
	checkConversionsFrom<unsigned>(errors);
	checkConversionsFrom<long>(errors);
	checkConversionsFrom<unsigned long>(errors);
	checkConversionsFrom<long long>(errors);
	checkConversionsFrom<unsigned long long>(errors);
	checkConversionsFrom<float>(errors);
	checkConversionsFrom<double>(errors);
	checkConversionsFrom<long double>(errors);
	checkConversionsFrom<char>(errors);
	checkConversionsFrom<bool>(errors);
	if (!errors.empty())
		failmsg(std::to_string(errors.size()) + " conversions differ, the first: " + errors.front());
}


void VarTest::testConstElementAccessDoesNotInsert()
{
	DynamicStruct ds;
	ds["a"] = 1;
	const Var sorted(ds);
	try { (void) sorted["x"]; fail("must throw"); }
	catch (NotFoundException&) {}
	assertEqual (1, sorted.size());
	assertTrue (sorted["a"] == 1);

	OrderedDynamicStruct ods;
	ods["a"] = 1;
	const Var ordered(ods);
	try { (void) ordered["x"]; fail("must throw"); }
	catch (NotFoundException&) {}
	assertEqual (1, ordered.size());

	Struct<int> is;
	is[1] = 1;
	const Var intKeys(is);
	try { (void) intKeys[2]; fail("must throw"); }
	catch (NotFoundException&) {}
	assertEqual (1, intKeys.size());
	assertTrue (intKeys[1] == 1);

	const Var array(Poco::Dynamic::Array{1, 2});
	try { (void) array[2]; fail("must throw"); }
	catch (RangeException&) {}
	assertTrue (array[1] == 2);

	Var mutableStruct(ds);
	mutableStruct["x"] = 2;
	assertEqual (2, mutableStruct.size());
	assertTrue (std::as_const(mutableStruct)["x"] == 2);
}


void VarTest::testConstElementAccessFromThreads()
{
	DynamicStruct ds;
	ds["a"] = 1;
	ds["b"] = 2;
	const Var shared(ds);
	std::atomic<int> errors(0);

	const auto reader = [&shared, &errors]()
	{
		for (int i = 0; i < 1000; ++i)
		{
			try
			{
				int sum = 0;
				for (const Var& member: shared) sum += member.convert<int>();
				if (sum != 3 || shared["a"] != 1) ++errors;
				(void) shared["missing"];
				++errors;
			}
			catch (NotFoundException&)
			{
			}
			catch (Exception&)
			{
				++errors;
			}
		}
	};
	std::thread first(reader);
	std::thread second(reader);
	first.join();
	second.join();

	assertEqual (0, errors.load());
	assertEqual (2, shared.size());
}


void VarTest::testStructIterationYieldsMembersInKeyOrder()
{
	Struct<int> intKeys;
	intKeys[7] = "seven";
	intKeys[-1] = "minus one";
	intKeys[3] = "three";
	Var v(intKeys);
	std::vector<std::string> values;
	for (auto it = v.begin(); it != v.end() && values.size() < 10; ++it) values.push_back(it->toString());
	assertTrue (values == std::vector<std::string>({"minus one", "three", "seven"}));
	assertEqual (3, v.size());

	DynamicStruct sorted;
	sorted["b"] = 2;
	sorted["a"] = 1;
	sorted["c"] = 3;
	const Var constSorted(sorted);
	std::vector<int> numbers;
	for (const Var& member: constSorted) numbers.push_back(member.convert<int>());
	assertTrue (numbers == std::vector<int>({1, 2, 3}));

	OrderedDynamicStruct ordered;
	ordered["b"] = 2;
	ordered["a"] = 1;
	ordered["c"] = 3;
	Var orderedVar(ordered);
	numbers.clear();
	for (Var& member: orderedVar) numbers.push_back(member.convert<int>());
	assertTrue (numbers == std::vector<int>({2, 1, 3}));
	assertEqual (3, orderedVar.size());

	Var sortedVar(sorted);
	for (Var& member: sortedVar) member = member.convert<int>() * 10;
	assertTrue (sortedVar["a"] == 10);
	assertTrue (sortedVar["c"] == 30);
}


void VarTest::testIteratorArithmeticAtEnd()
{
	Var array(Poco::Dynamic::Array{1, 2, 3});
	assertTrue (*(array.end() - 1) == 3);
	assertTrue (*--array.end() == 3);
	assertTrue (array.begin() + 3 == array.end());
	try { (void) (array.end() + 1); fail("must throw"); }
	catch (RangeException&) {}
	try { (void) (array.begin() - 1); fail("must throw"); }
	catch (RangeException&) {}
	try { (void) *array.end(); fail("must throw"); }
	catch (InvalidAccessException&) {}

	DynamicStruct ds;
	ds["a"] = 1;
	ds["b"] = 2;
	const Var structVar(ds);
	assertTrue (*(structVar.end() - 1) == 2);
	assertTrue (*(structVar.end() - 2) == 1);
	try { (void) (structVar.end() + 1); fail("must throw"); }
	catch (RangeException&) {}
}


void VarTest::testListIteratorMovesInBothDirections()
{
	Var list(Poco::Dynamic::List{0, 1, 2, 3, 4});
	int expected = 0;
	for (auto it = list.begin(); it != list.end(); ++it) assertTrue (*it == expected++);
	auto it = list.end();
	while (it != list.begin())
	{
		--it;
		assertTrue (*it == --expected);
	}
	assertTrue (*(it + 4) == 4);
	it = it + 3;
	assertTrue (*it == 3);
	it = it - 2;
	assertTrue (*it == 1);
	assertTrue (*(list.end() - 1) == 4);
	*it = 10;
	assertTrue (list[1] == 10);
}


void VarTest::testIteratorIsRandomAccessRange()
{
	static_assert(std::random_access_iterator<Var::Iterator>);
	static_assert(std::random_access_iterator<Var::ConstIterator>);
	static_assert(std::ranges::random_access_range<Var>);
	static_assert(std::ranges::random_access_range<const Var>);
	static_assert(std::same_as<std::iter_reference_t<Var::Iterator>, Var&>);
	static_assert(std::same_as<std::iter_reference_t<Var::ConstIterator>, const Var&>);
	static_assert(std::same_as<decltype(*std::declval<const Var&>().begin()), const Var&>);
	static_assert(std::convertible_to<Var::Iterator, Var::ConstIterator>);

	Var array(Poco::Dynamic::Array{1, 2, 3, 2});
	assertTrue (std::ranges::find(array, Var(3)) == array.begin() + 2);
	assertEqual (2, std::ranges::count(array, Var(2)));

	const Var& constArray = array;
	Var::ConstIterator constIt = array.begin();
	assertTrue (constIt == constArray.begin());
	assertTrue (constIt[3] == 2);
	assertTrue (*(1 + constIt) == 2);

	assertEqual (4, array.end() - array.begin());
	Var::Iterator it = array.begin();
	Var::Iterator previous = it++;
	assertTrue (previous == array.begin());
	assertTrue (it - previous == 1);
	it += 2;
	assertTrue (*it == 2);
	it -= 1;
	assertTrue (*it == 3);
	assertTrue (previous < it);
	assertTrue (Var::Iterator() == Var::Iterator());
}


void VarTest::testElementAccessOnNonContainerThrows()
{
	Var scalar(1);
	try { (void) scalar[0]; fail("must throw"); }
	catch (InvalidAccessException&) {}
	try { (void) std::as_const(scalar)["a"]; fail("must throw"); }
	catch (InvalidAccessException&) {}

	int count = 0;
	for (const Var& element: std::as_const(scalar))
	{
		assertTrue (&element == &scalar);
		++count;
	}
	assertEqual (1, count);
}


void VarTest::testPairElementAccessByName()
{
	Var pair(Pair<std::string>("key", 5));
	assertTrue (pair["key"] == 5);
	pair["key"] = 6;
	assertTrue (std::as_const(pair)["key"] == 6);
	try { (void) std::as_const(pair)["other"]; fail("must throw"); }
	catch (NotFoundException&) {}
}


void VarTest::testStructValueTypeIsContainerValueType()
{
	using Ordered = OrderedDynamicStruct;
	assertTrue ((std::is_same_v<Ordered::ValueType, std::remove_cvref_t<decltype(*std::declval<Ordered&>().begin())>>));
	assertTrue ((std::is_same_v<DynamicStruct::ValueType, std::remove_cvref_t<decltype(*std::declval<DynamicStruct&>().begin())>>));

	Ordered ordered;
	ordered["a"] = 1;
	const Ordered::ValueType& member = *ordered.begin();
	assertTrue (&member.second == &ordered.begin()->second);
	ordered.find("a").value() = 2;
	assertTrue (ordered["a"] == 2);

	DynamicStruct sorted;
	sorted["a"] = 1;
	const DynamicStruct::ValueType& sortedMember = *sorted.begin();
	assertTrue (&sortedMember.second == &sorted.begin()->second);
	sorted.find("a")->second = 2;
	assertTrue (sorted["a"] == 2);
}


template <typename S>
void VarTest::checkEraseReturnsNextIterator()
{
	S s;
	int i = 0;
	for (const char* name: {"a", "b", "c", "d", "e", "f"}) s[name] = i++;

	auto it = s.erase(s.find("d"));
	assertTrue (it != s.end());
	assertTrue (it->first == "e");
	assertTrue (it->second == 4);
	it = s.erase(s.find("f"));
	assertTrue (it == s.end());

	assertEqual (1, s.erase("a"));
	assertEqual (0, s.erase("a"));
	std::vector<std::string> names;
	std::vector<int> values;
	for (const auto& [name, value]: s)
	{
		names.push_back(name);
		values.push_back(value.template extract<int>());
	}
	assertTrue ((names == std::vector<std::string>{"b", "c", "e"}));
	assertTrue ((values == std::vector<int>{1, 2, 4}));
}


void VarTest::testStructEraseReturnsNextIterator()
{
	checkEraseReturnsNextIterator<DynamicStruct>();
	checkEraseReturnsNextIterator<OrderedDynamicStruct>();
}


void VarTest::testIntStructLookupNamesKey()
{
	const Struct<int> s;
	try
	{
		(void) s[42];
		fail("must throw");
	}
	catch (NotFoundException& exc)
	{
		assertEqual ("42", messageOf(exc));
		assertEqual (0, exc.code());
	}

	const Struct<int, OrderedMap<int, Var>, OrderedSet<int>> ordered;
	try
	{
		(void) ordered[-7];
		fail("must throw");
	}
	catch (NotFoundException& exc)
	{
		assertEqual ("-7", messageOf(exc));
	}

	const Var var(s);
	try
	{
		(void) var[42];
		fail("must throw");
	}
	catch (NotFoundException& exc)
	{
		assertEqual ("42", messageOf(exc));
	}
}


template <typename S>
void VarTest::checkAtThrowsNamingKey()
{
	S s;
	s["a"] = 1;
	s.at("a") = 2;
	assertTrue (std::as_const(s).at("a") == 2);
	try
	{
		(void) s.at("missing");
		fail("must throw");
	}
	catch (NotFoundException& exc)
	{
		assertEqual ("missing", messageOf(exc));
	}
	try
	{
		(void) std::as_const(s).at("missing");
		fail("must throw");
	}
	catch (NotFoundException& exc)
	{
		assertEqual ("missing", messageOf(exc));
	}
	assertEqual (1, s.size());
}


void VarTest::testStructAtThrowsNamingKey()
{
	checkAtThrowsNamingKey<DynamicStruct>();
	checkAtThrowsNamingKey<OrderedDynamicStruct>();

	Struct<int> intKeys;
	intKeys[1] = 1;
	assertTrue (intKeys.at(1) == 1);
	try
	{
		(void) intKeys.at(2);
		fail("must throw");
	}
	catch (NotFoundException& exc)
	{
		assertEqual ("2", messageOf(exc));
	}
	try
	{
		(void) intKeys.getVar(2);
		fail("must throw");
	}
	catch (NotFoundException& exc)
	{
		assertEqual ("2", messageOf(exc));
	}
}


void VarTest::testStructWithoutTransparentLookupInVar()
{
	using PlainStruct = Struct<std::string, std::map<std::string, Var>, std::set<std::string>>;
	PlainStruct plain;
	plain["a"] = 1;
	Var var(plain);
	assertTrue (var["a"] == 1);
	var["b"] = 2;
	assertTrue (var.extract<PlainStruct>().size() == 2);
	const Var constVar(plain);
	assertTrue (constVar["a"] == 1);
	try
	{
		(void) constVar["missing"];
		fail("must throw");
	}
	catch (NotFoundException&)
	{
	}
}


template <typename S>
void VarTest::checkHeterogeneousLookup()
{
	S s;
	s[std::string("first")] = 1;
	s.insert(std::string("second"), 2);

	const std::string_view text("first,second,third");
	const std::string_view first = text.substr(0, 5);
	const std::string_view second = text.substr(6, 6);
	const std::string_view third = text.substr(13);

	assertTrue (s.contains(first));
	assertTrue (s.contains("second"));
	assertFalse (s.contains(third));
	assertTrue (s.find(second) != s.end());
	assertTrue (s.find(third) == s.end());
	assertTrue (std::as_const(s).find("first") != std::as_const(s).end());
	assertTrue (s.at(second) == 2);
	assertTrue (std::as_const(s)[first] == 1);
	assertTrue (std::as_const(s)["second"] == 2);
	try
	{
		(void) std::as_const(s)[third];
		fail("must throw");
	}
	catch (NotFoundException& exc)
	{
		assertEqual ("third", messageOf(exc));
	}

	Var var(s);
	assertTrue (var[first] == 1);
	var[third] = 3;
	assertTrue (std::as_const(var)[third] == 3);
	assertEqual (3, var.size());
}


void VarTest::testStructHeterogeneousLookup()
{
	checkHeterogeneousLookup<DynamicStruct>();
	checkHeterogeneousLookup<OrderedDynamicStruct>();

	assertTrue (Var(OrderedDynamicStruct()).isOrdered());
	assertFalse (Var(DynamicStruct()).isOrdered());
	assertTrue ((Var(Struct<int, OrderedMap<int, Var>, OrderedSet<int>>()).isOrdered()));
	assertFalse (Var(Struct<int>()).isOrdered());
}


template <typename S>
void VarTest::checkLookupByConvertibleName()
{
	S s;
	(void) s["a"];
	(void) s[std::string("b")];
	assertEqual (2, s.size());
	try
	{
		(void) s[std::string_view("c")];
		fail ("must throw");
	}
	catch (NotFoundException&)
	{
	}
	assertEqual (2, s.size());

	const S& constStruct = s;
	const Var name("c");
	s[name] = 3;
	assertEqual (3, s.size());
	assertTrue (constStruct[name] == 3);
	assertTrue (s.at(name) == 3);
	assertTrue (constStruct.at(name) == 3);
	assertTrue (s.contains(name));
	assertTrue (s.find(name) != s.end());
	assertTrue (constStruct.find(name) != constStruct.end());
	assertEqual (1, s.erase(name));
	assertFalse (s.contains(name));
	assertEqual (2, s.size());
	Var mutableName("a");
	assertTrue (s.contains(mutableName));
	assertEqual (1, s.erase(mutableName));
	assertEqual (1, s.size());
	s[mutableName] = 1;
	try
	{
		(void) constStruct[name];
		fail ("must throw");
	}
	catch (NotFoundException& exc)
	{
		assertEqual ("c", messageOf(exc));
	}

	const ConvertsToString converted("d");
	s[converted] = 4;
	assertEqual (3, s.size());
	assertTrue (constStruct[converted] == 4);
	assertTrue (s.at(converted) == 4);
	assertTrue (constStruct.at(converted) == 4);
	assertTrue (s.contains(converted));
	assertTrue (s.find(converted) != s.end());
	assertTrue (constStruct.find(converted) != constStruct.end());
	assertEqual (1, s.erase(converted));
	assertFalse (s.contains(converted));
}


void VarTest::testStructLookupByConvertibleName()
{
	static_assert(!std::is_convertible_v<Var, std::string_view>);
	checkLookupByConvertibleName<DynamicStruct>();
	checkLookupByConvertibleName<OrderedDynamicStruct>();

	static_assert(std::is_same_v<Struct<int>::LookupKey, const int&>);
	Struct<int> intKeys;
	intKeys[1] = 2;
	assertTrue (intKeys.contains(1));
	assertTrue (intKeys.at(1) == 2);
	assertEqual (1, intKeys.erase(1));
}


template <typename S>
void VarTest::checkConstructionFromPairs()
{
	const S one{{"a", 1}};
	assertEqual (1, one.size());
	assertTrue (one["a"] == 1);
	const S several{{"a", 1}, {"b", 2}};
	assertEqual (2, several.size());
	assertTrue (several["b"] == 2);

	// A pair of string literals is also an iterator range, from which the container could be constructed.
	const S copyInitialized = {{"a", "x"}};
	assertTrue (copyInitialized["a"] == "x");
	const S copyInitializedSeveral = {{"a", "x"}, {"b", "y"}};
	assertEqual (2, copyInitializedSeveral.size());
	const S parenthesized({{"a", "x"}});
	assertTrue (parenthesized["a"] == "x");
	const S parenthesizedSeveral({{"a", "x"}, {"b", "y"}});
	assertEqual (2, parenthesizedSeveral.size());

	const auto sizeOf = [](const S& s) { return s.size(); };
	assertEqual (1, sizeOf({{"a", 1}}));
	assertEqual (2, sizeOf({{"a", 1}, {"b", 2}}));

	const Var var = S{{"a", 1}};
	assertTrue (var["a"] == 1);
	const Var varSeveral = S{{"a", 1}, {"b", 2}};
	assertEqual (2, varSeveral.size());

	const std::string name("a");
	const S mixed{{name, std::string("x")}, {"b", 2.5}, {"c", S{{"x", 1}}}};
	assertTrue (mixed["a"] == "x");
	assertTrue (mixed["b"] == 2.5);
	assertTrue (mixed["c"]["x"] == 1);
	const S nested{{"c", S{{"x", 1}}}};
	assertTrue (nested["c"]["x"] == 1);

	const S duplicate{{"a", 1}, {"a", 2}};
	assertEqual (1, duplicate.size());
	assertTrue (duplicate["a"] == 1);
}


void VarTest::testStructFromNameValuePairs()
{
	checkConstructionFromPairs<DynamicStruct>();
	checkConstructionFromPairs<OrderedDynamicStruct>();

	const OrderedDynamicStruct ordered{{"b", 1}, {"a", 2}};
	assertEqual ("b", ordered.begin()->first);
	const Struct<int> intKeys{{1, "x"}};
	assertTrue (intKeys[1] == "x");
}


template <typename S>
void VarTest::checkInsertMovesValue()
{
	S s;
	CopyCounter::resetCopies();
	s.insert("a", CopyCounter(1));
	Var value(CopyCounter(2));
	s.insert("b", std::move(value));
	S nested;
	nested.insert("c", CopyCounter(3));
	s.insert("nested", std::move(nested));
	assertEqual (0, CopyCounter::copies());
	assertEqual (1, s["a"].template extract<CopyCounter>().value());
	assertEqual (2, s["b"].template extract<CopyCounter>().value());
	assertEqual (3, s["nested"]["c"].template extract<CopyCounter>().value());

	const auto result = s.insert("a", 5);
	assertFalse (result.second);
	assertTrue (result.first->first == "a");
	assertEqual (1, s["a"].template extract<CopyCounter>().value());
}


void VarTest::testStructInsertMovesValue()
{
	checkInsertMovesValue<DynamicStruct>();
	checkInsertMovesValue<OrderedDynamicStruct>();
}


template <typename S>
void VarTest::checkTryEmplaceAndInsertOrAssign()
{
	S s;
	CopyCounter::resetCopies();
	auto result = s.tryEmplace("a", CopyCounter(1));
	assertTrue (result.second);
	assertTrue (result.first->first == "a");
	result = s.tryEmplace("a", CopyCounter(2));
	assertFalse (result.second);
	assertEqual (1, s["a"].template extract<CopyCounter>().value());

	result = s.insertOrAssign("a", CopyCounter(3));
	assertFalse (result.second);
	assertEqual (3, s["a"].template extract<CopyCounter>().value());
	result = s.insertOrAssign("b", CopyCounter(4));
	assertTrue (result.second);
	assertEqual (4, s["b"].template extract<CopyCounter>().value());
	assertEqual (0, CopyCounter::copies());

	const std::string existing("a");
	result = s.tryEmplace(existing, CopyCounter(5));
	assertFalse (result.second);
	assertTrue (result.first->first == "a");
	assertEqual (3, s["a"].template extract<CopyCounter>().value());
	result = s.insertOrAssign(existing, CopyCounter(6));
	assertFalse (result.second);
	assertTrue (result.first->first == "a");
	assertEqual (6, s["a"].template extract<CopyCounter>().value());
	const std::string added("d");
	result = s.tryEmplace(added, CopyCounter(7));
	assertTrue (result.second);
	assertTrue (result.first->first == "d");
	assertEqual ("d", added);
	std::string moved("e");
	result = s.insertOrAssign(std::move(moved), CopyCounter(8));
	assertTrue (result.second);
	assertTrue (result.first->first == "e");
	assertEqual (8, s["e"].template extract<CopyCounter>().value());
	assertEqual (0, CopyCounter::copies());

	const CopyCounter unused(9);
	result = s.tryEmplace(existing, unused);
	assertFalse (result.second);
	std::string existingName("a");
	result = s.tryEmplace(std::move(existingName), unused);
	assertFalse (result.second);
	assertTrue (result.first->first == "a");
	assertEqual (6, s["a"].template extract<CopyCounter>().value());
	assertEqual (0, CopyCounter::copies());
	std::string newName("f");
	result = s.tryEmplace(std::move(newName), CopyCounter(10));
	assertTrue (result.second);
	assertTrue (result.first->first == "f");
	assertEqual (10, s["f"].template extract<CopyCounter>().value());

	std::string name("c");
	s[std::move(name)] = 5;
	assertTrue (s["c"] == 5);
	assertEqual (6, s.size());
}


void VarTest::testStructTryEmplaceAndInsertOrAssign()
{
	checkTryEmplaceAndInsertOrAssign<DynamicStruct>();
	checkTryEmplaceAndInsertOrAssign<OrderedDynamicStruct>();
}


template <typename S>
void VarTest::checkEraseIf()
{
	S s;
	int i = 0;
	for (const char* name: {"f", "e", "d", "c", "b", "a"}) s[name] = i++;
	const auto erased = s.eraseIf([](const typename S::ValueType& member) { return member.second.template extract<int>() % 2 == 1; });
	assertEqual (3, erased);
	assertEqual (3, s.size());
	assertTrue (s.contains("f"));
	assertTrue (s.contains("d"));
	assertTrue (s.contains("b"));
	assertEqual (0, s.eraseIf([](const typename S::ValueType&) { return false; }));
}


void VarTest::testStructEraseIf()
{
	checkEraseIf<DynamicStruct>();
	checkEraseIf<OrderedDynamicStruct>();

	OrderedDynamicStruct ordered;
	for (const char* name: {"z", "y", "x", "w"}) ordered[name] = 0;
	ordered.eraseIf([](const OrderedDynamicStruct::ValueType& member) { return member.first == "y"; });
	std::vector<std::string> names;
	for (const auto& member: ordered) names.push_back(member.first);
	assertTrue ((names == std::vector<std::string>{"z", "x", "w"}));
}


void VarTest::testPairToStringIsConst()
{
	const Pair<std::string> pair("key", 1);
	assertEqual ("{ \"key\": 1 }", pair.toString());
	const Pair<int> intPair(2, "value");
	assertEqual ("{ \"2\": \"value\" }", intPair.toString());
	assertEqual (pair.toString(), Var(pair).convert<std::string>());
}


void VarTest::testStructAndPairCastMessages()
{
	const Var pair(Pair<std::string>("key", 1));
	try
	{
		(void) pair.convert<DateTime>();
		fail("must throw");
	}
	catch (BadCastException& exc)
	{
		assertEqual ("Can not convert " + Poco::demangle<Pair<std::string>>() + " to DateTime", messageOf(exc));
	}

	const Var ds(DynamicStruct{});
	try
	{
		(void) ds.convert<Timestamp>();
		fail("must throw");
	}
	catch (BadCastException& exc)
	{
		assertEqual ("Can not convert " + Poco::demangle<DynamicStruct>() + " to Timestamp", messageOf(exc));
	}
}


void VarTest::testOperatorReturnTypes()
{
	Var value = 1;
	assertTrue ((std::is_same_v<decltype(value + value), Var>));
	assertTrue ((std::is_same_v<decltype(value - 1), Var>));
	assertTrue ((std::is_same_v<decltype(1 * value), Var>));
	assertTrue ((std::is_same_v<decltype(2.0 / value), Var>));
	assertTrue ((std::is_same_v<decltype(value++), Var>));
	assertTrue ((std::is_same_v<decltype(value--), Var>));
}


void VarTest::testArithmeticTable()
{
	struct Operation
	{
		std::string symbol;
		Var (*apply)(const Var&, const Var&);
		int resultOfSixAndThree;
	};
	const std::vector<Operation> operations{
		{"+", [](const Var& left, const Var& right) { return left + right; }, 9},
		{"-", [](const Var& left, const Var& right) { return left - right; }, 3},
		{"*", [](const Var& left, const Var& right) { return left * right; }, 18},
		{"/", [](const Var& left, const Var& right) { return left / right; }, 2},
		{"%", [](const Var& left, const Var& right) { return left % right; }, 0}
	};

	std::vector<std::string> errors;
	for (const Operand& left: operandsOfEveryType(6))
	{
		for (const Operand& right: operandsOfEveryType(3))
		{
			for (const Operation& operation: operations)
			{
				const std::string what = describe(left.value, operation.symbol, right.value);
				const bool concatenates = left.kind == OperandKind::STRING && right.kind == OperandKind::STRING && operation.symbol == "+";
				try
				{
					const Var result = operation.apply(left.value, right.value);
					if (concatenates)
					{
						if (result.type() != typeid(std::string) || result.toString() != "63") errors.push_back(what + " gives " + result.toString());
					}
					else if (!isNumber(left.kind) || !isNumber(right.kind))
					{
						errors.push_back(what + " does not throw");
					}
					else if (result.type() != arithmeticResultType(left.kind, right.kind) || result != operation.resultOfSixAndThree)
					{
						errors.push_back(what + " gives " + result.typeName() + " " + result.toString());
					}
				}
				catch (InvalidAccessException&)
				{
					if (left.kind != OperandKind::EMPTY && right.kind != OperandKind::EMPTY) errors.push_back(what + " throws InvalidAccessException");
				}
				catch (InvalidArgumentException&)
				{
					if (concatenates || (isNumber(left.kind) && isNumber(right.kind)) || left.kind == OperandKind::EMPTY || right.kind == OperandKind::EMPTY)
						errors.push_back(what + " throws InvalidArgumentException");
				}
			}
		}
	}
	if (!errors.empty())
		failmsg(std::to_string(errors.size()) + " results differ, the first: " + errors.front());
}


void VarTest::testComparisonTable()
{
	std::vector<std::string> errors;
	for (const Operand& left: operandsOfEveryType(6))
	{
		for (const int number: {6, 3})
		{
			for (const Operand& right: operandsOfEveryType(number))
			{
				std::partial_ordering expected = kindPosition(left.kind) <=> kindPosition(right.kind);
				if (std::is_eq(expected) && left.kind == OperandKind::STRING)
					expected = std::string("6") <=> std::to_string(number);
				else if (std::is_eq(expected) && isNumber(left.kind))
					expected = 6 <=> number;

				if (!comparesAs(left.value, right.value, expected))
					errors.push_back(describe(left.value, "compared with", right.value) + " " + std::to_string(number));
			}
		}
	}

	const std::vector<std::pair<Var, int>> specialNumbers = specialNumbersWithRank();
	for (const auto& [left, leftRank]: specialNumbers)
	{
		for (const auto& [right, rightRank]: specialNumbers)
		{
			if (!comparesAs(left, right, leftRank <=> rightRank))
				errors.push_back(describe(left, "compared with", right) + " " + left.toString() + " " + right.toString());
		}
	}
	if (!errors.empty())
		failmsg(std::to_string(errors.size()) + " comparisons differ, the first: " + errors.front());
}


void VarTest::testOperatorsWithBuiltinOperand()
{
	Var price = 9.99;
	price *= 2;
	assertTrue (price.type() == typeid(double));
	assertEqualDelta (19.98, price.extract<double>(), 1e-12);

	assertFalse (Var(2.5) == 2);
	assertFalse (2 == Var(2.5));
	assertTrue (Var(2.5) != 2);
	assertTrue (Var(2.5) > 2);
	assertTrue (2 < Var(2.5));

	const Var half = 1 + Var(0.5);
	assertTrue (half.type() == typeid(double));
	assertTrue (half == 1.5);
	assertTrue (Var(0.5) + 1 == 1.5);

	assertTrue (Var(std::string("abc")) + '!' == "abc!");
	assertTrue (Var(std::string("abc")) + "!" == "abc!");
	assertTrue ("x" + Var(std::string("y")) == "xy");
	assertTrue (std::string("x") + Var(std::string("y")) == "xy");

	// A std::string_view operand is a string, not a Var holding a std::string_view.
	const Var text = std::string("x");
	assertTrue (text == std::string_view("x"));
	assertTrue (std::string_view("x") == text);
	assertTrue (text < std::string_view("y"));
	assertTrue (std::string_view("w") < text);
	const Var appended = text + std::string_view("y");
	assertTrue (appended.type() == typeid(std::string));
	assertTrue (appended == "xy");
	assertTrue (std::string_view("w") + text == "wx");

	// A type with a conversion operator to Var compares as the Var it converts to.
	assertTrue (Var(7) == ConvertsToVar());
	assertTrue (ConvertsToVar() == Var(7));
	assertTrue (Var(6) < ConvertsToVar());

	int sum = 5;
	sum += Var(2.5);
	assertEqual (7, sum);
	Poco::Int8 small = 100;
	assertTrue (throws<RangeException>([&small] { return small += Var(100); }));
	assertEqual (100, small);
	Poco::UInt8 unsignedSmall = 3;
	assertTrue (throws<RangeException>([&unsignedSmall] { return unsignedSmall -= Var(5); }));
	double quotient = 1;
	quotient /= Var(0);
	assertTrue (std::isinf(quotient));
}


void VarTest::testArithmeticOfMixedVars()
{
	const Var sum = Var(1) + Var(2.5);
	assertTrue (sum.type() == typeid(double));
	assertTrue (sum == 3.5);
	const Var reversed = Var(2.5) + Var(1);
	assertTrue (reversed.type() == typeid(double));
	assertTrue (reversed == 3.5);

	// Var::parse() holds an integer that fits as Int64, so 3 - 5 is -2.
	const Var parsed = Var::parse("[3,5]");
	const Var difference = parsed[0] - parsed[1];
	assertTrue (difference.type() == typeid(Poco::Int64));
	assertTrue (difference == -2);

	assertTrue (throws<InvalidArgumentException>([] { return Var(true) + Var(true); }));
	assertTrue (throws<InvalidArgumentException>([] { return Var('a') - Var(100); }));
	assertTrue (throws<RangeException>([] { return Var(Poco::UInt8(97)) - Var(Poco::UInt8(100)); }));
	assertTrue (throws<InvalidArgumentException>([] { return Var(1) + Var(std::string("2")); }));

	const Var longDouble = Var(1.5L) + 1;
	assertTrue (longDouble.type() == typeid(long double));
	assertTrue (longDouble.extract<long double>() == 2.5L);
}


void VarTest::testIntegerArithmeticIsChecked()
{
	static constexpr Poco::Int64 MAX = std::numeric_limits<Poco::Int64>::max();
	static constexpr Poco::Int64 MIN = std::numeric_limits<Poco::Int64>::min();
	static constexpr Poco::UInt64 UMAX = std::numeric_limits<Poco::UInt64>::max();

	assertTrue (throws<RangeException>([] { return Var(MAX) + 1; }));
	assertTrue (throws<RangeException>([] { return Var(MIN) - 1; }));
	assertTrue (throws<RangeException>([] { return Var(MAX) * 2; }));
	assertTrue (throws<RangeException>([] { return Var(MIN) * -1; }));
	assertTrue (throws<RangeException>([] { return Var(MIN) / -1; }));
	assertTrue (Var(MIN) + MAX == -1);
	assertTrue (Var(MAX) - MAX == 0);
	assertTrue (Var(MIN) / 1 == MIN);

	assertTrue (throws<RangeException>([] { return Var(UMAX) + Var(Poco::UInt64(1)); }));
	assertTrue (throws<RangeException>([] { return Var(Poco::UInt64(3)) - Var(Poco::UInt64(5)); }));
	assertTrue (throws<RangeException>([] { return Var(Poco::UInt64(1) << 32) * Var(Poco::UInt64(1) << 32); }));
	assertTrue (Var(UMAX) * Var(Poco::UInt64(1)) == UMAX);

	// Mixed signedness computes in Int64, into which the unsigned operand must fit.
	assertTrue (throws<RangeException>([] { return Var(UMAX) + Var(-1); }));
	const Var mixed = Var(Poco::Int64(-2)) + Var(Poco::UInt64(5));
	assertTrue (mixed.type() == typeid(Poco::Int64));
	assertTrue (mixed == 3);

	Var value = MAX;
	assertTrue (throws<RangeException>([&value] { return value += 1; }));
	assertTrue (value.type() == typeid(Poco::Int64));
	assertTrue (value == MAX);
}


void VarTest::testDivisionByZero()
{
	assertTrue (throws<InvalidArgumentException>([] { return Var(1) / Var(0); }));
	assertTrue (throws<InvalidArgumentException>([] { return Var(Poco::UInt8(1)) / Var(Poco::UInt8(0)); }));
	assertTrue (throws<InvalidArgumentException>([] { return 1 / Var(0); }));
	Var value = 1;
	assertTrue (throws<InvalidArgumentException>([&value] { return value /= 0; }));
	assertTrue (value == 1);

	const Var positive = Var(1.0) / Var(0);
	assertTrue (positive.type() == typeid(double));
	assertTrue (std::isinf(positive.extract<double>()) && positive.extract<double>() > 0);
	const Var negative = Var(-1) / Var(0.0);
	assertTrue (std::isinf(negative.extract<double>()) && negative.extract<double>() < 0);
	assertTrue (std::isnan((Var(0.0) / Var(0.0)).extract<double>()));
	assertTrue (std::isinf((Var(1.0L) / Var(0)).extract<long double>()));
}


void VarTest::testModuloOperator()
{
	assertTrue (Var(7) % 3 == 1);
	assertTrue (Var(-7) % 3 == -1);
	assertTrue (Var(std::numeric_limits<Poco::Int64>::min()) % -1 == 0);
	assertTrue (throws<InvalidArgumentException>([] { return Var(7) % Var(0); }));
	assertTrue (throws<InvalidArgumentException>([] { return Var(Poco::UInt64(7)) % Var(Poco::UInt64(0)); }));

	const Var remainder = Var(7.5) % 2;
	assertTrue (remainder.type() == typeid(double));
	assertTrue (remainder == 1.5);
	assertTrue (std::isnan((Var(7.5) % Var(0.0)).extract<double>()));

	Var value = 7;
	value %= 4;
	assertTrue (value == 3);
	int builtin = 7;
	builtin %= Var(4);
	assertEqual (3, builtin);
	assertTrue (10 % Var(4) == 2);
}


void VarTest::testIncrementAndDecrement()
{
	Var big = Poco::Int64(3000000000);
	++big;
	assertTrue (big.type() == typeid(Poco::Int64));
	assertTrue (big == Poco::Int64(3000000001));

	Var number = 5;
	const Var previous = number++;
	assertTrue (previous.type() == typeid(int));
	assertTrue (previous == 5);
	assertTrue (number.type() == typeid(int));
	assertTrue (number == 6);
	assertTrue (--number == 5);
	assertTrue (number.type() == typeid(int));

	// The type held is kept, so its limits are the limits of the increment and the decrement.
	Var byte = Poco::UInt8(254);
	++byte;
	assertTrue (byte.type() == typeid(Poco::UInt8));
	assertTrue (byte == 255);
	assertTrue (throws<RangeException>([&byte] { return ++byte; }));
	assertTrue (byte.type() == typeid(Poco::UInt8));
	assertTrue (byte == 255);
	Var lowest = Poco::Int8(-128);
	assertTrue (throws<RangeException>([&lowest] { return lowest--; }));
	assertTrue (lowest.type() == typeid(Poco::Int8));
	assertTrue (lowest == -128);
	Var aboveSigned = Poco::UInt64(1) << 63;
	++aboveSigned;
	assertTrue (aboveSigned.type() == typeid(Poco::UInt64));
	assertTrue (aboveSigned == (Poco::UInt64(1) << 63) + 1);

	Var letter = 'a';
	assertTrue (throws<InvalidArgumentException>([&letter] { return --letter; }));
	assertTrue (letter == 'a');
	Var fraction = 1.5;
	assertTrue (throws<InvalidArgumentException>([&fraction] { return ++fraction; }));
	assertTrue (fraction == 1.5);

	Var top = std::numeric_limits<Poco::Int64>::max();
	assertTrue (throws<RangeException>([&top] { return ++top; }));
	assertTrue (top == std::numeric_limits<Poco::Int64>::max());
	Var zero = Poco::UInt64(0);
	assertTrue (throws<RangeException>([&zero] { return zero--; }));
	assertTrue (zero.type() == typeid(Poco::UInt64));

	Var flag = true;
	assertTrue (throws<InvalidArgumentException>([&flag] { return ++flag; }));
	Var empty;
	assertTrue (throws<InvalidAccessException>([&empty] { return empty++; }));
	assertTrue (throws<InvalidAccessException>([&empty] { return --empty; }));
	assertTrue (empty.isEmpty());
}


void VarTest::testComparisonOrder()
{
	assertTrue (Var(2) < Var(10));
	assertTrue (Var(std::string("10")) < Var(std::string("2")));

	assertTrue (Var() == Var());
	assertTrue (Var() <= Var());
	assertFalse (Var() < Var());
	assertTrue (Var() < Var(false));
	assertTrue (Var(false) < Var(true));
	assertTrue (Var(true) < Var(0));
	assertFalse (Var(true) == Var(1));
	assertTrue (Var(100) < Var(std::string("1")));
	assertTrue (Var(std::string("z")) < Var(DateTime(1970, 1, 1)));
	assertTrue (Var(DateTime(2026, 1, 1)) < Var(UUID("f81d4fae-7dec-11d0-a765-00a0c91e6bf6")));

	assertTrue (Var(2) == Var(2.0));
	assertTrue (Var(1.5f) == Var(1.5L));
	assertTrue (Var(-0.0) == Var(0));
	assertTrue (Var(Poco::Int8(-1)) < Var(Poco::UInt64(0)));
	assertTrue (Var(std::numeric_limits<Poco::UInt64>::max()) > Var(Poco::Int64(-1)));
	assertTrue (Var(1e300) > Var(std::numeric_limits<Poco::UInt64>::max()));
	assertTrue (Var(Poco::Int64(9007199254740993)) > Var(9007199254740992.0));
	assertTrue (Var(Poco::UInt64(9007199254740992)) == Var(9007199254740992.0));
	assertTrue (Var(-2.5) < Var(-2));

	// A NaN follows every other number and equals every NaN, also with a built-in operand.
	constexpr double NAN_VALUE = std::numeric_limits<double>::quiet_NaN();
	const Var nan = NAN_VALUE;
	assertTrue (nan == nan);
	assertTrue (nan == NAN_VALUE);
	assertTrue (NAN_VALUE == nan);
	assertTrue (nan == std::numeric_limits<float>::quiet_NaN());
	assertTrue (Var(std::numeric_limits<float>::quiet_NaN()) == std::numeric_limits<float>::quiet_NaN());
	assertTrue (nan != 1.0);
	assertTrue (nan > Var(1));
	assertTrue (nan > std::numeric_limits<double>::infinity());
	assertTrue (Var(1.0) < NAN_VALUE);
	assertTrue (nan < Var(std::string()));
	assertTrue ((nan <=> Var(1)) == std::partial_ordering::greater);
	assertTrue ((nan <=> NAN_VALUE) == std::partial_ordering::equivalent);
	assertTrue ((Var(1.5) <=> NAN_VALUE) == std::partial_ordering::less);

	assertTrue (Var(DateTime(2026, 1, 1)) == Var(DateTime(2026, 1, 1).timestamp()));
	assertTrue (Var(DateTime(2026, 1, 1)) == Var(LocalDateTime(3600, DateTime(2026, 1, 1))));
	assertTrue (Var(DateTime(2026, 1, 1)) < Var(DateTime(2026, 1, 2)));

	assertTrue (Var(std::vector<Var>{1, 2}) == Var(std::vector<Var>{1, 2}));
	assertTrue (Var(UUID("f81d4fae-7dec-11d0-a765-00a0c91e6bf6")) < Var(UUID("f81d4fae-7dec-11d0-a765-00a0c91e6bf7")));
	assertTrue (throws<BadCastException>([] { return Var(std::pair<int, int>(1, 2)) == Var(std::pair<int, int>(1, 2)); }));
}


void VarTest::testSortMixedValues()
{
	const UUID uuid("f81d4fae-7dec-11d0-a765-00a0c91e6bf6");
	constexpr double INF = std::numeric_limits<double>::infinity();
	constexpr double NAN_VALUE = std::numeric_limits<double>::quiet_NaN();
	std::vector<Var> values{Var(std::string("b")), Var(NAN_VALUE), Var(3), Var(), Var(true), Var(uuid), Var(2.5),
		Var(DateTime(2026, 1, 2)), Var(false), Var(INF), Var(Poco::Int8(-1)), Var(std::string("10")),
		Var(Poco::UInt64(9007199254740992)), Var(9007199254740992.0), Var(std::numeric_limits<float>::quiet_NaN()),
		Var(Poco::Int64(9007199254740993)), Var(Timestamp(0)), Var('a'), Var(-INF), Var(std::string()), Var(),
		Var(-0.0), Var(0), Var(0.0), Var(1.5L)};
	const std::vector<Var> expected{Var(), Var(), Var(false), Var(true), Var(-INF), Var(-1), Var(0), Var(0), Var(0),
		Var(1.5), Var(2.5), Var(3), Var(9007199254740992.0), Var(9007199254740992.0),
		Var(Poco::Int64(9007199254740993)), Var(INF), Var(NAN_VALUE), Var(NAN_VALUE), Var(std::string()),
		Var(std::string("10")), Var(std::string("a")), Var(std::string("b")), Var(Timestamp(0)), Var(DateTime(2026, 1, 2)),
		Var(uuid)};

	std::sort(values.begin(), values.end());
	assertTrue (std::is_sorted(values.begin(), values.end()));
	assertEqual (expected.size(), values.size());
	for (std::size_t i = 0; i < values.size(); ++i)
	{
		if (values[i] != expected[i]) failmsg("position " + std::to_string(i) + " holds " + values[i].toString());
	}

	// A strict weak order: irreflexive, transitive, and incomparability is transitive.
	const auto incomparable = [](const Var& a, const Var& b) { return !(a < b) && !(b < a); };
	std::vector<std::string> errors;
	for (const Var& a: values)
	{
		if (a < a) errors.push_back(describe(a, "less than itself", a));
		for (const Var& b: values)
		{
			const int outcomes = (a < b) + (a == b) + (b < a);
			if (outcomes != 1 || (a < b) != (b > a) || (a <= b) != !(b < a) || (a == b) != incomparable(a, b))
				errors.push_back(describe(a, "compared with", b));
			for (const Var& c: values)
			{
				if ((a < b && b < c && !(a < c)) || (incomparable(a, b) && incomparable(b, c) && !incomparable(a, c)))
					errors.push_back(describe(a, "not transitive with", b) + " and " + c.typeName());
			}
		}
	}
	if (!errors.empty())
		failmsg(std::to_string(errors.size()) + " comparisons are not a strict weak order, the first: " + errors.front());
}


void VarTest::testNumberWithTypeIdOfAnotherLibrary()
{
	static_assert(VarHolderImpl<ForeignNumber>::TYPE_ID > Poco::Impl::JSON_TYPE_ID_BASE,
		"the holder must have a type id outside the range of Foundation");
	const Var number = ForeignNumber{5};
	assertTrue (number == Var(5));
	assertTrue (Var(5.0) == number);
	assertTrue (number < Var(5.5));
	assertTrue (number < Var(std::string()));
	const Var sum = number + 1;
	assertTrue (sum.type() == typeid(Poco::Int64));
	assertTrue (sum == 6);
}


void VarTest::testCharPointerIsStoredAsString()
{
	char text[] = "abc";
	char* pText = text;
	const char* pConstText = text;
	const Var fromPointer(pText);
	const Var fromConstPointer(pConstText);
	const Var fromArray(text);
	const Var fromLiteral("abc");
	text[0] = 'x';
	for (const Var* pVar: {&fromPointer, &fromConstPointer, &fromArray, &fromLiteral})
	{
		assertTrue (pVar->type() == typeid(std::string));
		assertTrue (*pVar == "abc");
		assertEqual ("abc", pVar->toString());
		assertEqual ("\"abc\"", Var::toString(*pVar));
	}

	Var assigned(1);
	assigned = pText;
	assertTrue (assigned.type() == typeid(std::string));
	assertTrue (assigned == "xbc");
	assigned = 1;
	assigned = text;
	assertTrue (assigned.type() == typeid(std::string));
	assertTrue (assigned == "xbc");

	assigned = std::string(40, 'z') + "end";
	assigned = assigned.extract<std::string>().c_str() + 40;
	assertTrue (assigned == "end");

	const Var fromEmpty("");
	assertTrue (fromEmpty.type() == typeid(std::string));
	assertTrue (fromEmpty.extract<std::string>().empty());
}


void VarTest::testStringViewIsStoredAsString()
{
	std::string text("abcdef");
	const std::string_view view(text.data(), 3);
	const Var fromView(view);
	const Var fromRvalue(std::string_view(text).substr(3));
	Var assigned(1);
	assigned = view;
	text.assign("xxxxxx");
	assertTrue (fromView.type() == typeid(std::string));
	assertTrue (fromView == "abc");
	assertTrue (fromRvalue.type() == typeid(std::string));
	assertTrue (fromRvalue == "def");
	assertTrue (assigned.type() == typeid(std::string));
	assertTrue (assigned == "abc");
	assertEqual ("\"abc\"", Var::toString(fromView));

	const Var fromTemporary(std::string_view(std::string(40, 'y')));
	assertTrue (fromTemporary == std::string(40, 'y'));

	assigned = std::string(40, 'z') + "end";
	assigned = std::string_view(assigned.extract<std::string>()).substr(40);
	assertTrue (assigned == "end");

	const Var fromEmpty(std::string_view{});
	assertTrue (fromEmpty.type() == typeid(std::string));
	assertTrue (fromEmpty.extract<std::string>().empty());
	assigned = std::string_view{};
	assertTrue (assigned.type() == typeid(std::string));
	assertTrue (assigned.extract<std::string>().empty());
}


void VarTest::testNullCharPointerThrows()
{
	const char* pNull = nullptr;
	assertTrue (throws<InvalidArgumentException>([pNull] { return Var(pNull); }));
	Var target(1);
	assertTrue (throws<InvalidArgumentException>([&target, pNull] { target = pNull; }));
	assertTrue (target == 1);
}


void VarTest::testJSONParseDecodesUnicodeEscapes()
{
	assertEqual ("Jos\xC3\xA9", Var::parse("\"Jos\\u00e9\"").extract<std::string>());
	assertEqual ("\xE2\x82\xAC", Var::parse("[\"\\u20AC\"]")[0].extract<std::string>());
	// U+1F600 as a surrogate pair
	assertEqual ("\xF0\x9F\x98\x80", Var::parse("\"\\ud83d\\uDE00\"").extract<std::string>());
	assertEqual (std::string(1, '\0'), Var::parse("\"\\u0000\"").extract<std::string>());
	assertEqual ("\"\\/\b\f\n\r\t", Var::parse("\"\\\"\\\\\\/\\b\\f\\n\\r\\t\"").extract<std::string>());

	const std::string invalid[] = { "\"\\ud83d\"", "\"\\ud83dx\"", "\"\\ud83d\\u0041\"", "\"\\ude00\"",
		"\"\\u12\"", "\"\\u12g4\"", "\"\\u+123\"", "\"\\x41\"", "\"\\a\"", "\"\\" };
	for (const std::string& json: invalid)
	{
		if (!throws<SyntaxException>([&json] { return Var::parse(json); }))
			failmsg("invalid escape sequence - must throw: " + json);
	}
}


void VarTest::testJSONParseRejectsMalformedText()
{
	const std::string inputs[] = { "", " ", "[1,,2]", "{\"a\":}", "[1] x", "[1,]", "{\"a\":1,}", "[01]", "-",
		"+1", ".5", "1.", "1e", "1e+", "--1", "abc", "'a'", "tru", "nulls", "{1:2}", "{\"a\" 1}", "[1 2]",
		"\"a", "\"a\x01\"", "[\"a\tb\"]", "\v1", "1\f", "[", "{" };
	for (const std::string& json: inputs)
	{
		if (!throws<SyntaxException>([&json] { return Var::parse(json); }))
			failmsg("malformed JSON - must throw: " + json);
	}

	const Var value = Var::parse(" \t\r\n[ 1 , {\"a\" : true } ]\n");
	assertEqual (2, value.size());
	assertTrue (value[1]["a"] == true);
}


void VarTest::testJSONParseNumbers()
{
	const Var exponent = Var::parse("1e3");
	assertTrue (exponent.type() == typeid(double));
	assertTrue (exponent == 1000.0);
	assertTrue (Var::parse("-2.5E-1") == -0.25);
	assertTrue (Var::parse("1E+2") == 100.0);
	assertTrue (Var::parse("0.5").type() == typeid(double));

	assertTrue (Var::parse("3").type() == typeid(Poco::Int64));
	assertTrue (Var::parse("-0").type() == typeid(Poco::Int64));
	const Var maxSigned = Var::parse("9223372036854775807");
	assertTrue (maxSigned.type() == typeid(Poco::Int64));
	assertTrue (maxSigned == std::numeric_limits<Poco::Int64>::max());
	const Var minSigned = Var::parse("-9223372036854775808");
	assertTrue (minSigned.type() == typeid(Poco::Int64));
	assertTrue (minSigned == std::numeric_limits<Poco::Int64>::min());
	const Var aboveSigned = Var::parse("9223372036854775808");
	assertTrue (aboveSigned.type() == typeid(Poco::UInt64));
	assertTrue (aboveSigned == Poco::UInt64(9223372036854775808ULL));
	const std::string outOfRange[] = { "18446744073709551616", "-9223372036854775809", "[100000000000000000000000]",
		"1e400", "-1e400", "1.8e308", "{\"a\":-2E+999}" };
	for (const std::string& json: outOfRange)
	{
		if (!throws<RangeException>([&json] { return Var::parse(json); }))
			failmsg("number out of range - must throw RangeException: " + json);
	}
	const Var underflow = Var::parse("1e-400");
	assertTrue (underflow.type() == typeid(double));
	assertTrue (underflow == 0.0);
}


void VarTest::testContainerToStringAssigns()
{
	std::string text("x");
	Var(std::vector<Var>{1, 2}).convert(text);
	assertEqual ("[ 1, 2 ]", text);
	text = "x";
	Var(std::list<Var>{1, 2}).convert(text);
	assertEqual ("[ 1, 2 ]", text);
	text = "x";
	Var(std::deque<Var>{1, 2}).convert(text);
	assertEqual ("[ 1, 2 ]", text);
	text = "x";
	Var(Pair<std::string>("k", 1)).convert(text);
	assertEqual ("{ \"k\": 1 }", text);
}


void VarTest::testJSONOutputOfUTF16String()
{
	const auto text = UnicodeConverter::to<UTF16String>("Jos\xC3\xA9 \"q\"");
	const std::string expected("\"Jos\xC3\xA9 \\\"q\\\"\"");
	assertEqual (expected, Var::toString(Var(text)));
	DynamicStruct object;
	object["name"] = text;
	assertEqual ("{ \"name\": " + expected + " }", Var::toString(object));
	assertEqual ("{ \"name\": " + expected + " }", Var(object).convert<std::string>());
	assertEqual ("[ " + expected + " ]", Var::toString(std::vector<Var>{Var(text)}));
	assertEqual ("\"\"", Var::toString(Var(UTF16String())));
}


void VarTest::testJSONOutputOfNonFiniteNumbers()
{
	const double inf = std::numeric_limits<double>::infinity();
	const double nan = std::numeric_limits<double>::quiet_NaN();
	assertEqual ("null", Var::toString(Var(nan)));
	assertEqual ("null", Var::toString(Var(inf)));
	assertEqual ("null", Var::toString(Var(-inf)));
	assertEqual ("null", Var::toString(Var(std::numeric_limits<float>::infinity())));
	assertEqual ("null", Var::toString(Var(std::numeric_limits<long double>::quiet_NaN())));
	assertEqual ("[ 1.5, null, null ]", Var::toString(std::vector<Var>{Var(1.5), Var(nan), Var(inf)}));
	DynamicStruct object;
	object["x"] = nan;
	assertEqual ("{ \"x\": null }", Var(object).convert<std::string>());
}


void VarTest::testJSONRoundTripOfNestedValues()
{
	DynamicStruct inner;
	inner["text"] = "quote \" backslash \\ slash / control \x01\x1f tab \t newline \n";
	inner["unicode"] = "Jos\xC3\xA9 \xF0\x9F\x98\x80";
	inner["empty"] = "";
	inner["null"] = Var();
	inner["true"] = true;
	inner["false"] = false;
	inner["integer"] = -42;
	inner["large"] = std::numeric_limits<Poco::UInt64>::max();
	inner["fraction"] = 0.1;
	inner["tiny"] = 5e-324;
	inner["huge"] = 1.7976931348623157e308;
	DynamicStruct outer;
	outer["object"] = inner;
	outer["array"] = std::vector<Var>{Var(inner), Var(std::vector<Var>()), Var(DynamicStruct()), Var(1), Var("x")};
	const Var value(outer);

	const std::string json = Var::toString(value);
	const Var parsed = Var::parse(json);
	assertTrue (parsed == value);
	assertEqual (json, Var::toString(parsed));
	for (const auto& [name, member]: inner)
	{
		assertTrue (parsed["object"][name] == member);
		assertTrue (parsed["array"][0][name] == member);
	}
}


void VarTest::testAppendJSON()
{
	std::string json("[");
	Var(1).appendJSON(json);
	json.append(", ");
	Var().appendJSON(json);
	json.append(", ");
	Var("a\"b").appendJSON(json);
	json.append(", ");
	Pair<std::string>("k", 2).appendJSON(json);
	json.append("]");
	assertEqual ("[1, null, \"a\\\"b\", { \"k\": 2 }]", json);
}


void VarTest::testVisitorAcceptsAnyInvocable()
{
	Visitor visitor;
	assertTrue (visitor.addHandler<int>([](const int& value) { visitedValue = value; }));
	assertTrue (visitor.addHandler<std::string>(visitString));
	assertTrue (visitor.addHandler<double>(std::function<void(const double&)>([](const double& value) { visitedValue = value; })));
	int calls = 0;
	assertTrue (visitor.addHandler<Poco::Int64>([&calls, count = 0](Poco::Int64) mutable { calls = ++count; }));
	assertTrue (!visitor.addHandler<int>([](const int&) { visitedValue = -1; }));

	assertTrue (visitor.visit(Var(5)));
	assertTrue (visitedValue == 5);
	assertTrue (visitor.visit(Var("text")));
	assertTrue (visitedValue == "text");
	assertTrue (visitor.visit(Var(2.5)));
	assertTrue (visitedValue == 2.5);
	assertTrue (visitor.visit(Var(Poco::Int64(1))));
	assertTrue (visitor.visit(Var(Poco::Int64(1))));
	assertEqual (2, calls);
	assertTrue (!visitor.visit(Var(Poco::Int8(1))));
	assertTrue (!visitor.visit(Var()));
}


void VarTest::testLogicalOperatorsConvertToBool()
{
	assertTrue (Var(1) && Var("yes"));
	assertTrue (!(Var(0.0) || Var("false")));
	assertTrue (Var(true) || Var());
	assertTrue (!(Var(false) && Var()));
	assertTrue (throws<InvalidAccessException>([] { return Var() || Var(true); }));
	assertTrue (throws<InvalidAccessException>([] { return Var() && true; }));
	assertTrue (throws<InvalidAccessException>([] { return !Var(); }));
	assertTrue (throws<InvalidAccessException>([] { return Var(false) || Var(); }));
	assertTrue (throws<InvalidAccessException>([] { return Var(true) && Var(); }));

	int evaluated = 0;
	const auto right = [&evaluated] { ++evaluated; return Var(true); };
	assertTrue (Var(true) || right());
	assertTrue (!(Var(false) && right()));
	assertEqual (0, evaluated);
}


void VarTest::testJSONOutputOfNegativeZero()
{
	assertEqual ("0", Var::toString(Var(-0.0)));
	assertEqual ("0", Var::toString(Var(-0.0f)));
	assertEqual ("0", Var::toString(Var(-0.0L)));
	assertEqual ("0", Var::toString(Var(0.0)));

	const std::string json = Var::toString(Var::parse("[-0.0,-0e5,-1e-400,0.0]"));
	assertEqual ("[ 0, 0, 0, 0 ]", json);
	assertEqual (json, Var::toString(Var::parse(json)));
}


void VarTest::testFloatingPointToIntegerTruncates()
{
	assertTrue (Var(-0.5).convert<Poco::UInt32>() == 0);
	assertTrue (Var(-0.9f).convert<Poco::UInt8>() == 0);
	assertTrue (Var(-128.5).convert<Poco::Int8>() == -128);
	assertTrue (Var(127.9).convert<Poco::Int8>() == 127);
	assertTrue (Var(255.9L).convert<Poco::UInt8>() == 255);
	assertTrue (throws<RangeException>([] { return Var(-1.0).convert<Poco::UInt32>(); }));
	assertTrue (throws<RangeException>([] { return Var(-129.0).convert<Poco::Int8>(); }));
	assertTrue (throws<RangeException>([] { return Var(128.0).convert<Poco::Int8>(); }));
	assertTrue (throws<RangeException>([] { return Var(std::numeric_limits<double>::quiet_NaN()).convert<Poco::Int32>(); }));
}


void VarTest::testLocalDateTimeConvertsToUTC()
{
	const DateTime utc(2024, 1, 1, 8);
	const Var local(LocalDateTime(7200, utc));
	assertTrue (local.convert<Timestamp>() == utc.timestamp());
	assertTrue (local.convert<DateTime>() == utc);
	assertTrue (local.convert<Poco::Int64>() == utc.timestamp().epochMicroseconds());
	assertTrue (local.convert<Poco::UInt64>() == static_cast<Poco::UInt64>(utc.timestamp().epochMicroseconds()));
	assertTrue (local == Var(utc));
	assertTrue (local == Var(utc.timestamp()));

	const Var str(std::string("2024-01-01T10:00:00+02:00"));
	assertTrue (Var(str.convert<LocalDateTime>()).convert<Timestamp>() == str.convert<Timestamp>());

	// The UTC time of the last hour of the year 9999 at -02:00 is in the year 10000.
	const Var late(LocalDateTime(-7200, DateTime(9999, 12, 31, 23), false));
	assertTrue (throws<RangeException>([&late] { return late.convert<DateTime>(); }));
	assertTrue (late.convert<Timestamp>() == DateTime(9999, 12, 31, 23).timestamp() + 2 * Timespan::HOURS);
}


void VarTest::testTimeStringOutsideDateTimeRange()
{
	for (const std::string text: {"9999-12-31T23:59:59.5-23:00", "0000-01-01T00:00:00.5+23:00", "9999-12-31T23:59:59-23:00"})
	{
		const Var str(text);
		assertTrue (throws<RangeException>([&str] { return str.convert<DateTime>(); }));
		assertTrue (throws<RangeException>([&str] { return str.convert<Timestamp>(); }));
		assertTrue (throws<RangeException>([&str] { return str.convert<LocalDateTime>(); }));
		const Var utf16(UnicodeConverter::to<UTF16String>(text));
		assertTrue (throws<RangeException>([&utf16] { return utf16.convert<DateTime>(); }));
		assertTrue (throws<RangeException>([&utf16] { return utf16.convert<LocalDateTime>(); }));
	}

	assertTrue (Var(std::string("9999-12-31T22:59:59-01:00")).convert<DateTime>() == DateTime(9999, 12, 31, 23, 59, 59));
	assertTrue (Var(std::string("0000-01-01T01:00:00+01:00")).convert<DateTime>() == DateTime(0, 1, 1));
	assertTrue (Var(std::string("0000-01-01T01:00:00+01:00")).convert<LocalDateTime>().utc() == DateTime(0, 1, 1));
}


void VarTest::testVisitorRejectsNullHandler()
{
	Visitor visitor;
	void (*pHandler)(const int&) = nullptr;
	assertTrue (throws<InvalidArgumentException>([&visitor, pHandler] { return visitor.addHandler<int>(pHandler); }));
	assertTrue (throws<InvalidArgumentException>([&visitor] { return visitor.addHandler<int>(std::function<void(const int&)>()); }));
	int (Dummy::*pMember)() const = nullptr;
	assertTrue (throws<InvalidArgumentException>([&visitor, pMember] { return visitor.addHandler<Dummy>(pMember); }));
	assertTrue (!visitor.visit(Var(1)));
	assertTrue (!visitor.visit(Var(Dummy(1))));
}


void VarTest::testIteratorMoveByLowestDifference()
{
	Var array = std::vector<Var>{1, 2};
	VarIterator it = array.begin();
	constexpr auto LOWEST = std::numeric_limits<VarIterator::difference_type>::min();
	assertTrue (throws<RangeException>([&it] { return it -= LOWEST; }));
	assertTrue (throws<RangeException>([&it] { return it - LOWEST; }));
	assertTrue (it == array.begin());
}


void VarTest::testCompareWithEnumerator()
{
	const Var small(Number::SMALL);
	assertTrue (small == Number::SMALL);
	assertTrue (small != Number::BIG);
	assertTrue (Number::SMALL == small);
	assertTrue (small < Number::BIG);
	assertTrue (Number::BIG > small);
	assertTrue (small == 32);
}


void VarTest::testCharIsACharacterInOperators()
{
	const Var letter('a');
	assertTrue (!letter.isNumeric());
	assertTrue (!letter.isInteger());
	assertTrue (!letter.isSigned());
	assertTrue (!letter.isString());
	assertTrue (letter.convert<int>() == 97);
	assertTrue (letter.convert<std::string>() == "a");

	const Var appended = Var(std::string("abc")) + '!';
	assertTrue (appended.type() == typeid(std::string));
	assertTrue (appended == "abc!");
	const Var letters = Var('a') + Var('b');
	assertTrue (letters.type() == typeid(std::string));
	assertTrue (letters == std::string("ab"));
	assertTrue (Var('a') + "bc" == "abc");
	assertTrue ("x" + Var('a') == "xa");
	assertTrue ('x' + Var(std::string("a")) == "xa");

	assertTrue (letter == 'a');
	assertTrue (letter == "a");
	assertTrue (letter == Var(std::string("a")));
	assertTrue (Var(std::string("a")) == 'a');
	assertTrue (letter != 97);
	assertTrue (Var(97) != letter);
	assertTrue (Var(100) < letter);
	assertTrue (Var('a') < Var('b'));
	assertTrue (Var('a') < "b");
	// The bytes order as unsigned on every platform, as in std::string.
	assertTrue (Var('\xff') > Var('a'));
	assertTrue (Var('\xff') > 'a');
	assertTrue (Var(std::string("\xff")) > 'a');

	assertTrue (throws<InvalidArgumentException>([] { return Var('a') + 1; }));
	assertTrue (throws<InvalidArgumentException>([] { return Var('a') - Var(100); }));
	assertTrue (throws<InvalidArgumentException>([] { return Var(1) * 'a'; }));
	Var increment('a');
	assertTrue (throws<InvalidArgumentException>([&increment] { return ++increment; }));
	assertTrue (!CompoundAssignableFromVar<char>);
	assertTrue (CompoundAssignableFromVar<signed char>);
	assertTrue (CompoundAssignableFromVar<unsigned char>);

	assertEqual ("\"a\"", Var::toString(letter));
	assertEqual ("\"\\\"\"", Var::toString(Var('"')));
	assertEqual ("[ \"a\" ]", Var::toString(std::vector<Var>{letter}));
}


void VarTest::testCompoundAssignmentKeepsType()
{
	Var number = 5;
	number += 2;
	assertTrue (number.type() == typeid(int));
	assertTrue (number == 7);
	number *= Var(Poco::UInt64(3));
	assertTrue (number.type() == typeid(int));
	assertTrue (number == 21);
	number -= 2.5;
	assertTrue (number.type() == typeid(int));
	assertTrue (number == 18);
	number /= 4;
	assertTrue (number == 4);
	number %= 3;
	assertTrue (number.type() == typeid(int));
	assertTrue (number == 1);
	assertTrue ((Var(5) + 2).type() == typeid(Poco::Int64));

	Var small = Poco::Int8(100);
	assertTrue (throws<RangeException>([&small] { return small += 100; }));
	assertTrue (small.type() == typeid(Poco::Int8));
	assertTrue (small == 100);
	Var unsignedSmall = Poco::UInt16(3);
	assertTrue (throws<RangeException>([&unsignedSmall] { return unsignedSmall -= 5; }));
	assertTrue (unsignedSmall.type() == typeid(Poco::UInt16));
	assertTrue (unsignedSmall == 3);
	Var negative = -7;
	negative /= 2.0;
	assertTrue (negative.type() == typeid(int));
	assertTrue (negative == -3);

	Var single = 1.5f;
	single += 1;
	assertTrue (single.type() == typeid(float));
	assertTrue (single == 2.5f);
	assertTrue (throws<RangeException>([&single] { return single *= 1e300; }));
	assertTrue (single.type() == typeid(float));
	assertTrue (single == 2.5f);
	Var real = 1.0;
	real += 1.5L;
	assertTrue (real.type() == typeid(double));
	assertTrue (real == 2.5);
	Var extended = 1.5L;
	extended += 1;
	assertTrue (extended.type() == typeid(long double));
	assertTrue (extended == 2.5L);

	// An enumeration keeps its type; the range is the range of its underlying type.
	enum class Level: Poco::Int8
	{
		LOW = 1,
		HIGH = 127
	};
	Var level = Level::LOW;
	level += 1;
	assertTrue (level.type() == typeid(Level));
	assertTrue (level.extract<Level>() == static_cast<Level>(2));
	++level;
	assertTrue (level.type() == typeid(Level));
	assertTrue (level.extract<Level>() == static_cast<Level>(3));
	level *= 2.5;
	assertTrue (level.extract<Level>() == static_cast<Level>(7));
	Var top = Level::HIGH;
	assertTrue (throws<RangeException>([&top] { return ++top; }));
	assertTrue (throws<RangeException>([&top] { return top -= 300; }));
	assertTrue (top.type() == typeid(Level));
	assertTrue (top.extract<Level>() == Level::HIGH);

	Var text = std::string("ab");
	text += "c";
	assertTrue (text.type() == typeid(std::string));
	assertTrue (text == "abc");
	text += '!';
	assertTrue (text == "abc!");
	assertTrue (throws<InvalidArgumentException>([&text] { return text -= "c"; }));
	assertTrue (throws<InvalidArgumentException>([&text] { return text += 1; }));
	assertTrue (text == "abc!");
	Var letter = 'a';
	letter += 'b';
	assertTrue (letter.type() == typeid(std::string));
	assertTrue (letter == "ab");

	Var empty;
	assertTrue (throws<InvalidAccessException>([&empty] { return empty += 1; }));
	assertTrue (empty.isEmpty());
}


void VarTest::testStructKeyAndValueViews()
{
	DynamicStruct sorted;
	sorted.insert("b", 2);
	sorted.insert("a", 1);
	assertTrue (std::ranges::equal(std::views::keys(sorted), std::vector<std::string>{"a", "b"}));
	assertTrue (std::ranges::equal(std::views::values(sorted), std::vector<Var>{1, 2}));
	const DynamicStruct& constSorted = sorted;
	assertTrue (std::ranges::equal(std::views::keys(constSorted), std::vector<std::string>{"a", "b"}));

	OrderedDynamicStruct ordered;
	ordered.insert("b", 2);
	ordered.insert("a", 1);
	assertTrue (std::ranges::equal(std::views::keys(ordered), std::vector<std::string>{"b", "a"}));
	assertTrue (std::ranges::equal(std::views::values(ordered), std::vector<Var>{2, 1}));
	const OrderedDynamicStruct& constOrdered = ordered;
	assertTrue (std::ranges::equal(std::views::values(constOrdered), std::vector<Var>{2, 1}));
}


template <typename C>
void VarTest::checkSequenceIterator()
{
	Var sequence = C{1, 2, 3};
	VarIterator it = sequence.begin();
	assertTrue (*it == 1);
	assertTrue (it[2] == 3);
	*it = 10;
	assertTrue (sequence[0] == 10);
	sequence[1] = "text";
	++it;
	assertTrue (*it == "text");
	it += 2;
	assertTrue (it == sequence.end());
	assertTrue (throws<InvalidAccessException>([&it] { return *it; }));
	try
	{
		++it;
		fail("must throw");
	}
	catch (RangeException& exc)
	{
		assertEqual ("End of iterator reached.", messageOf(exc));
	}
	assertTrue (it == sequence.end());
	--it;
	assertTrue (*it == 3);

	const Var& constSequence = sequence;
	ConstVarIterator constIt = constSequence.begin();
	try
	{
		--constIt;
		fail("must throw");
	}
	catch (RangeException& exc)
	{
		assertEqual ("Beginning of iterator reached.", messageOf(exc));
	}
	assertTrue (constIt == constSequence.begin());
	assertEqual (10, constIt->convert<int>());
	assertTrue (std::ranges::find(constSequence, Var(3)) == constSequence.end() - 1);
	assertEqual (3, constSequence.end() - constSequence.begin());
	std::string joined;
	for (const Var& element: constSequence) joined += element.convert<std::string>();
	assertEqual ("10text3", joined);
}


void VarTest::testSequenceIteratorAccessesElementsInPlace()
{
	checkSequenceIterator<std::vector<Var>>();
	checkSequenceIterator<std::deque<Var>>();
	checkSequenceIterator<std::list<Var>>();
}


void VarTest::testIteratorWithoutElementsOfVarThrows()
{
	VarIterator unset;
	assertTrue (throws<InvalidAccessException>([&unset] { return *unset; }));
	assertTrue (throws<InvalidAccessException>([&unset] { return ++unset; }));

	Var numbers = std::vector<int>{1, 2};
	VarIterator it = numbers.begin();
	assertTrue (throws<InvalidAccessException>([&it] { return *it; }));
	++it;
	assertTrue (++it == numbers.end());
}


void VarTest::setUp()
{
}


void VarTest::tearDown()
{
}


CppUnit::Test* VarTest::suite()
{
	CppUnit::TestSuite* pSuite = new CppUnit::TestSuite("VarTest");

	CppUnit_addTest(pSuite, VarTest, testInt8);
	CppUnit_addTest(pSuite, VarTest, testInt16);
	CppUnit_addTest(pSuite, VarTest, testInt32);
	CppUnit_addTest(pSuite, VarTest, testInt64);
	CppUnit_addTest(pSuite, VarTest, testUInt8);
	CppUnit_addTest(pSuite, VarTest, testUInt16);
	CppUnit_addTest(pSuite, VarTest, testUInt32);
	CppUnit_addTest(pSuite, VarTest, testUInt64);
	CppUnit_addTest(pSuite, VarTest, testBool);
	CppUnit_addTest(pSuite, VarTest, testChar);
	CppUnit_addTest(pSuite, VarTest, testFloat);
	CppUnit_addTest(pSuite, VarTest, testDouble);
	CppUnit_addTest(pSuite, VarTest, testLong);
	CppUnit_addTest(pSuite, VarTest, testULong);
	CppUnit_addTest(pSuite, VarTest, testLongLong);
	CppUnit_addTest(pSuite, VarTest, testULongLong);
	CppUnit_addTest(pSuite, VarTest, testString);
	CppUnit_addTest(pSuite, VarTest, testUDT);
	CppUnit_addTest(pSuite, VarTest, testConversionOperator);
	CppUnit_addTest(pSuite, VarTest, testComparisonOperators);
	CppUnit_addTest(pSuite, VarTest, testArithmeticOperators);
	CppUnit_addTest(pSuite, VarTest, testLimitsInt);
	CppUnit_addTest(pSuite, VarTest, testLimitsFloat);
	CppUnit_addTest(pSuite, VarTest, testCtor);
	CppUnit_addTest(pSuite, VarTest, testIsStruct);
	CppUnit_addTest(pSuite, VarTest, testIsArray);
	CppUnit_addTest(pSuite, VarTest, testArrayIdxOperator);
	CppUnit_addTest(pSuite, VarTest, testDynamicPair);
	CppUnit_addTest(pSuite, VarTest, testDynamicStructBasics);
	CppUnit_addTest(pSuite, VarTest, testOrderedDynamicStructBasics);
	CppUnit_addTest(pSuite, VarTest, testDynamicStructEmptyString);
	CppUnit_addTest(pSuite, VarTest, testDynamicStructNoEscapeString);
	CppUnit_addTest(pSuite, VarTest, testDynamicStructString);
	CppUnit_addTest(pSuite, VarTest, testOrderedDynamicStructString);
	CppUnit_addTest(pSuite, VarTest, testDynamicStructInt);
	CppUnit_addTest(pSuite, VarTest, testOrderedDynamicStructInt);
	CppUnit_addTest(pSuite, VarTest, testSharedPtr);
	CppUnit_addTest(pSuite, VarTest, testArrayToString);
	CppUnit_addTest(pSuite, VarTest, testArrayToStringEscape);
	CppUnit_addTest(pSuite, VarTest, testStructToString);
	CppUnit_addTest(pSuite, VarTest, testOrderedStructToString);
	CppUnit_addTest(pSuite, VarTest, testStructToStringEscape);
	CppUnit_addTest(pSuite, VarTest, testArrayOfStructsToString);
	CppUnit_addTest(pSuite, VarTest, testStructWithArraysToString);
	CppUnit_addTest(pSuite, VarTest, testJSONDeserializeString);
	CppUnit_addTest(pSuite, VarTest, testJSONDeserializePrimitives);
	CppUnit_addTest(pSuite, VarTest, testJSONDeserializeArray);
	CppUnit_addTest(pSuite, VarTest, testJSONDeserializeStruct);
	CppUnit_addTest(pSuite, VarTest, testJSONDeserializeComplex);
	CppUnit_addTest(pSuite, VarTest, testJSONRoundtripStruct);
	CppUnit_addTest(pSuite, VarTest, testJSONDeserializeArrayWrongClose);
	CppUnit_addTest(pSuite, VarTest, testJSONDeserializeMalformed);
	CppUnit_addTest(pSuite, VarTest, testJSONDeserializeNestingLimit);
	CppUnit_addTest(pSuite, VarTest, testDate);
	CppUnit_addTest(pSuite, VarTest, testUUID);
	CppUnit_addTest(pSuite, VarTest, testEmpty);
	CppUnit_addTest(pSuite, VarTest, testIterator);
	CppUnit_addTest(pSuite, VarTest, testIteratorSwap);
	CppUnit_addTest(pSuite, VarTest, testVarVisitor);
	CppUnit_addTest(pSuite, VarTest, testEnumType);
	CppUnit_addTest(pSuite, VarTest, testAssignFromOwnContent);
	CppUnit_addTest(pSuite, VarTest, testEmplace);
	CppUnit_addTest(pSuite, VarTest, testExtractMutable);
	CppUnit_addTest(pSuite, VarTest, testSwap);
	CppUnit_addTest(pSuite, VarTest, testOverAlignedValue);
	CppUnit_addTest(pSuite, VarTest, testFailedCopyLeavesTargetEmpty);
	CppUnit_addTest(pSuite, VarTest, testFailedCopyKeepsTargetValue);
	CppUnit_addTest(pSuite, VarTest, testLocalStorage);
	CppUnit_addTest(pSuite, VarTest, testCopyOnlyValue);
	CppUnit_addTest(pSuite, VarTest, testMoveUsesNothrowCopy);
	CppUnit_addTest(pSuite, VarTest, testThrowingHolderConstructorIsNotLocal);
	CppUnit_addTest(pSuite, VarTest, testDefaultMoveToOfLocalHolder);
	CppUnit_addTest(pSuite, VarTest, testCopyAssignmentPaths);
	CppUnit_addTest(pSuite, VarTest, testPlaceholderMarks);
	CppUnit_addTest(pSuite, VarTest, testPlaceholderFailedEmplaceLeavesItEmpty);
	CppUnit_addTest(pSuite, VarTest, testDerivedHolderIsDestroyed);
	CppUnit_addTest(pSuite, VarTest, testContentIsDestroyed);
	CppUnit_addTest(pSuite, VarTest, testStringAssignmentKeepsBuffer);
	CppUnit_addTest(pSuite, VarTest, testConvertibleRvalueUsesConversion);
	CppUnit_addTest(pSuite, VarTest, testMoveDoesNotCopy);
	CppUnit_addTest(pSuite, VarTest, testMoveKeepsValue);
	CppUnit_addTest(pSuite, VarTest, testStorageSize);
	CppUnit_addTest(pSuite, VarTest, testExtractPredefinedTypes);
	CppUnit_addTest(pSuite, VarTest, testExtractRejectsSimilarTypes);
	CppUnit_addTest(pSuite, VarTest, testExtractTypeWithoutTypeId);
	CppUnit_addTest(pSuite, VarTest, testDerivedHolderHasTypeIdOfBase);
	CppUnit_addTest(pSuite, VarTest, testPlaceholderTypeId);
	CppUnit_addTest(pSuite, VarTest, testTypeIdsAreDistinct);
	CppUnit_addTest(pSuite, VarTest, testDerivedHolderDoesNotInheritTypeId);
	CppUnit_addTest(pSuite, VarTest, testLongConvertsAtItsWidth);
	CppUnit_addTest(pSuite, VarTest, testIntegerToFloatingPointIsExact);
	CppUnit_addTest(pSuite, VarTest, testStringToTimeUsesZoneOffset);
	CppUnit_addTest(pSuite, VarTest, testEmptyUTF16StringIsFalse);
	CppUnit_addTest(pSuite, VarTest, testEpochMicrosecondsOutsideDateTimeRange);
	CppUnit_addTest(pSuite, VarTest, testEveryIntegerTypeConvertsToTimeValues);
	CppUnit_addTest(pSuite, VarTest, testNegativeEpochToUnsigned);
	CppUnit_addTest(pSuite, VarTest, testIsArrayOnlyForContainers);
	CppUnit_addTest(pSuite, VarTest, testCharConvertsAsUnsignedByte);
	CppUnit_addTest(pSuite, VarTest, testNumbersConvertToUTF16String);
	CppUnit_addTest(pSuite, VarTest, testUUIDConvertsToUUID);
	CppUnit_addTest(pSuite, VarTest, testTimeValuesKeepFractionalSeconds);
	CppUnit_addTest(pSuite, VarTest, testBoolIsNotNumeric);
	CppUnit_addTest(pSuite, VarTest, testStringToNumberIsConsistent);
	CppUnit_addTest(pSuite, VarTest, testStringToIntegerRange);
	CppUnit_addTest(pSuite, VarTest, testInfinityConvertsToFloat);
	CppUnit_addTest(pSuite, VarTest, testEnumConvertsAsUnderlyingType);
	CppUnit_addTest(pSuite, VarTest, testLongDouble);
	CppUnit_addTest(pSuite, VarTest, testLongDoubleToString);
	CppUnit_addTest(pSuite, VarTest, testNumericConversionBoundaries);
	CppUnit_addTest(pSuite, VarTest, testConstElementAccessDoesNotInsert);
	CppUnit_addTest(pSuite, VarTest, testConstElementAccessFromThreads);
	CppUnit_addTest(pSuite, VarTest, testStructIterationYieldsMembersInKeyOrder);
	CppUnit_addTest(pSuite, VarTest, testIteratorArithmeticAtEnd);
	CppUnit_addTest(pSuite, VarTest, testListIteratorMovesInBothDirections);
	CppUnit_addTest(pSuite, VarTest, testIteratorIsRandomAccessRange);
	CppUnit_addTest(pSuite, VarTest, testElementAccessOnNonContainerThrows);
	CppUnit_addTest(pSuite, VarTest, testPairElementAccessByName);
	CppUnit_addTest(pSuite, VarTest, testStructValueTypeIsContainerValueType);
	CppUnit_addTest(pSuite, VarTest, testStructEraseReturnsNextIterator);
	CppUnit_addTest(pSuite, VarTest, testIntStructLookupNamesKey);
	CppUnit_addTest(pSuite, VarTest, testStructAtThrowsNamingKey);
	CppUnit_addTest(pSuite, VarTest, testStructWithoutTransparentLookupInVar);
	CppUnit_addTest(pSuite, VarTest, testStructHeterogeneousLookup);
	CppUnit_addTest(pSuite, VarTest, testStructLookupByConvertibleName);
	CppUnit_addTest(pSuite, VarTest, testStructFromNameValuePairs);
	CppUnit_addTest(pSuite, VarTest, testStructInsertMovesValue);
	CppUnit_addTest(pSuite, VarTest, testStructTryEmplaceAndInsertOrAssign);
	CppUnit_addTest(pSuite, VarTest, testStructEraseIf);
	CppUnit_addTest(pSuite, VarTest, testPairToStringIsConst);
	CppUnit_addTest(pSuite, VarTest, testStructAndPairCastMessages);
	CppUnit_addTest(pSuite, VarTest, testOperatorReturnTypes);
	CppUnit_addTest(pSuite, VarTest, testArithmeticTable);
	CppUnit_addTest(pSuite, VarTest, testComparisonTable);
	CppUnit_addTest(pSuite, VarTest, testOperatorsWithBuiltinOperand);
	CppUnit_addTest(pSuite, VarTest, testArithmeticOfMixedVars);
	CppUnit_addTest(pSuite, VarTest, testIntegerArithmeticIsChecked);
	CppUnit_addTest(pSuite, VarTest, testDivisionByZero);
	CppUnit_addTest(pSuite, VarTest, testModuloOperator);
	CppUnit_addTest(pSuite, VarTest, testIncrementAndDecrement);
	CppUnit_addTest(pSuite, VarTest, testComparisonOrder);
	CppUnit_addTest(pSuite, VarTest, testSortMixedValues);
	CppUnit_addTest(pSuite, VarTest, testNumberWithTypeIdOfAnotherLibrary);
	CppUnit_addTest(pSuite, VarTest, testCharPointerIsStoredAsString);
	CppUnit_addTest(pSuite, VarTest, testStringViewIsStoredAsString);
	CppUnit_addTest(pSuite, VarTest, testNullCharPointerThrows);
	CppUnit_addTest(pSuite, VarTest, testJSONParseDecodesUnicodeEscapes);
	CppUnit_addTest(pSuite, VarTest, testJSONParseRejectsMalformedText);
	CppUnit_addTest(pSuite, VarTest, testJSONParseNumbers);
	CppUnit_addTest(pSuite, VarTest, testContainerToStringAssigns);
	CppUnit_addTest(pSuite, VarTest, testJSONOutputOfUTF16String);
	CppUnit_addTest(pSuite, VarTest, testJSONOutputOfNonFiniteNumbers);
	CppUnit_addTest(pSuite, VarTest, testJSONRoundTripOfNestedValues);
	CppUnit_addTest(pSuite, VarTest, testAppendJSON);
	CppUnit_addTest(pSuite, VarTest, testVisitorAcceptsAnyInvocable);
	CppUnit_addTest(pSuite, VarTest, testLogicalOperatorsConvertToBool);
	CppUnit_addTest(pSuite, VarTest, testJSONOutputOfNegativeZero);
	CppUnit_addTest(pSuite, VarTest, testFloatingPointToIntegerTruncates);
	CppUnit_addTest(pSuite, VarTest, testLocalDateTimeConvertsToUTC);
	CppUnit_addTest(pSuite, VarTest, testTimeStringOutsideDateTimeRange);
	CppUnit_addTest(pSuite, VarTest, testVisitorRejectsNullHandler);
	CppUnit_addTest(pSuite, VarTest, testIteratorMoveByLowestDifference);
	CppUnit_addTest(pSuite, VarTest, testCompareWithEnumerator);
	CppUnit_addTest(pSuite, VarTest, testCharIsACharacterInOperators);
	CppUnit_addTest(pSuite, VarTest, testCompoundAssignmentKeepsType);
	CppUnit_addTest(pSuite, VarTest, testStructKeyAndValueViews);
	CppUnit_addTest(pSuite, VarTest, testSequenceIteratorAccessesElementsInPlace);
	CppUnit_addTest(pSuite, VarTest, testIteratorWithoutElementsOfVarThrows);

	return pSuite;
}
