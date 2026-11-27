//
// VarHolder.h
//
// Library: Foundation
// Package: Dynamic
// Module:  VarHolder
//
// Definition of the VarHolder class.
//
// Copyright (c) 2007, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//


#ifndef Foundation_VarHolder_INCLUDED
#define Foundation_VarHolder_INCLUDED


#include "Poco/Foundation.h"
#include "Poco/Types.h"
#include "Poco/NumberFormatter.h"
#include "Poco/NumberParser.h"
#include "Poco/NumericString.h"
#include "Poco/DateTime.h"
#include "Poco/Timestamp.h"
#include "Poco/LocalDateTime.h"
#include "Poco/DateTimeFormat.h"
#include "Poco/DateTimeFormatter.h"
#include "Poco/DateTimeParser.h"
#include "Poco/String.h"
#include "Poco/JSONString.h"
#include "Poco/UnicodeConverter.h"
#include "Poco/UTFString.h"
#include "Poco/UTF8String.h"
#include "Poco/UUID.h"
#include "Poco/Placeholder.h"
#include "Poco/Debugger.h"
#include "Poco/Exception.h"
#include <vector>
#include <list>
#include <deque>
#include <map>
#include <set>
#include <functional>
#include <typeinfo>
#include <type_traits>
#include <limits>
#include <cmath>
#include <cstdint>
#include <array>
#include <cctype>
#include <charconv>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>


POCO_CHECK_MINMAX_MACROS


namespace Poco::Dynamic {


class Var;

template <typename T>
class VarHolderImpl;

template <typename K, typename M, typename S>
class Struct;

template <typename K>
class Pair;


namespace Impl {

[[nodiscard]] bool Foundation_API isJSONString(const Var& any);
	/// Returns true for values that should be JSON-formatted as string.


void Foundation_API appendJSONKey(std::string& val, const Var& any);
	/// Converts the any to a JSON key (i.e. wraps it into double quotes
	/// regardless of the underlying type) and appends it to val.


void Foundation_API appendJSONString(std::string& val, const Var& any);
	/// Converts the any to a JSON string (i.e. wraps it into double quotes)
	/// regardless of the underlying type) and appends it to val.


void Foundation_API appendJSONValue(std::string& val, const Var& any, bool wrap = true);
	/// Converts the any to a JSON value (if underlying type qualifies
	/// as string - see isJSONString() - it is wrapped into double quotes)
	/// and appends it to val.
	/// Wrapping can be prevented (useful for appending JSON fragments) by setting
	/// the wrap argument to false.


template <typename C>
void containerToJSON(C& cont, std::string& val)
{
	// Serialize in JSON format. Note: although this is a vector<T>, the code only
	// supports vector<Var>. Total specialization is not possible
	// because of the cyclic dependency between Var and VarHolder

	// JSON format definition: [ n times: elem ',' ], no ',' for last elem
	val.append("[ ");
	typename C::const_iterator it = cont.begin();
	typename C::const_iterator itEnd = cont.end();
	if (!cont.empty())
	{
		appendJSONValue(val, *it);
		++it;
	}
	for (; it != itEnd; ++it)
	{
		val.append(", ");
		appendJSONValue(val, *it);
	}
	val.append(" ]");
}


template <typename K>
void appendJSONMember(std::string& val, const K& name, const Var& value, bool wrap = true)
	/// Appends a member of a JSON object to val: the name as a JSON string,
	/// ": " and the value as appendJSONValue() appends it.
{
	if constexpr (std::is_same_v<K, std::string>)
		val.append(Poco::toJSON(name));
	else
		appendJSONKey(val, name);
	val.append(": ");
	appendJSONValue(val, value, wrap);
}


template <typename T>
concept NumericValue = std::is_arithmetic_v<T> && !std::is_same_v<T, bool> && !std::is_same_v<T, char> &&
	!std::is_same_v<T, wchar_t> && !std::is_same_v<T, char8_t> && !std::is_same_v<T, char16_t> &&
	!std::is_same_v<T, char32_t>;
	/// The arithmetic types that VarHolderImpl holds as numbers:
	/// all but bool and the character types.


template <typename T>
concept EnumValue = std::is_enum_v<T>;
	/// The enumeration types, which VarHolderImpl converts as their underlying type.


template <typename T>
[[nodiscard]] constexpr bool isIntegerType()
	/// Returns true if T is an integral type other than bool. Applied to the number types
	/// and to the underlying types of enumerations.
{
	return std::is_integral_v<T> && !std::is_same_v<T, bool>;
}


template <typename T>
[[nodiscard]] constexpr bool isSignedType()
	/// Returns true if a Var holding a T is signed: T is signed and not char,
	/// which Var converts as an unsigned byte on every platform.
{
	return std::is_signed_v<T> && !std::is_same_v<T, char>;
}


template <typename T>
[[nodiscard]] constexpr bool isNumericType()
	/// Returns true if T is an arithmetic type other than bool. Applied to the number types
	/// and to the underlying types of enumerations.
{
	return std::is_arithmetic_v<T> && !std::is_same_v<T, bool>;
}


[[noreturn]] void Foundation_API throwRangeException(const std::string& value, const std::type_info& from, const std::type_info& to);
	/// Throws a RangeException saying that the given value of type from
	/// does not fit into type to.


template <typename To, typename From>
[[noreturn]] void throwRangeException(From from)
	/// Throws a RangeException saying that from does not fit into type To.
{
	throwRangeException(std::to_string(from), typeid(From), typeid(To));
}


template <typename To, typename From>
[[nodiscard]] To convertNumber(From from)
	/// Converts the arithmetic value from to To and returns it.
	///
	/// A char converts as an unsigned byte, so a char target takes the values 0 to 255.
	/// A bool converts to 0 or 1, and a number converts to bool as from != 0.
	/// An integer converts to a floating-point type only if the result is exact.
	/// A floating-point value converts to an integer type by truncation; NaN and
	/// infinity do not convert. A finite floating-point value converts to a smaller
	/// floating-point type only if it is within its range; infinity and NaN convert.
	///
	/// Throws a RangeException if the value does not fit into To.
{
	static_assert(std::is_arithmetic_v<To> && std::is_arithmetic_v<From>, "convertNumber() requires arithmetic types");

	if constexpr (std::is_same_v<From, char>)
	{
		return convertNumber<To>(static_cast<unsigned char>(from));
	}
	else if constexpr (std::is_same_v<To, char>)
	{
		return static_cast<char>(convertNumber<unsigned char>(from));
	}
	else if constexpr (std::is_same_v<To, bool>)
	{
		return from != 0;
	}
	else if constexpr (std::is_same_v<From, To> || std::is_same_v<From, bool>)
	{
		return static_cast<To>(from);
	}
	else if constexpr (std::is_integral_v<From> && std::is_integral_v<To>)
	{
		if (!std::in_range<To>(from)) throwRangeException<To>(from);
		return static_cast<To>(from);
	}
	else if constexpr (std::is_integral_v<From>)
	{
		// max() + 1 = 2^digits is exact in To; a value rounded up to it is outside the range of From,
		// so it is rejected before the conversion back.
		constexpr To UPPER = static_cast<To>(std::uintmax_t{1} << (std::numeric_limits<From>::digits - 1)) * 2;
		const To to = static_cast<To>(from);
		if (!(to < UPPER) || static_cast<From>(to) != from) throwRangeException<To>(from);
		return to;
	}
	else if constexpr (std::is_integral_v<To>)
	{
		// lowest() and 2^digits are exact in From (max() may round up); the negated comparison rejects NaN.
		constexpr From LOWER = static_cast<From>(std::numeric_limits<To>::lowest());
		constexpr From UPPER = static_cast<From>(std::uintmax_t{1} << (std::numeric_limits<To>::digits - 1)) * 2;
		const From truncated = std::trunc(from);
		if (!(truncated >= LOWER && truncated < UPPER)) throwRangeException<To>(from);
		return static_cast<To>(truncated);
	}
	else
	{
		if (std::isfinite(from) && (from < std::numeric_limits<To>::lowest() || from > std::numeric_limits<To>::max()))
			throwRangeException<To>(from);
		return static_cast<To>(from);
	}
}


template <typename To>
[[noreturn]] void throwIntegerParseError(const std::string& str)
	/// Throws the exception for a string that NumberParser cannot parse as a 64-bit
	/// integer: a RangeException if str is a decimal integer outside the range of
	/// Int64 (for a signed To or a negative number) or UInt64, otherwise a SyntaxException.
{
	const auto isSpace = [](char ch) { return std::isspace(static_cast<unsigned char>(ch)) != 0; };
	std::string_view text(str);
	while (!text.empty() && isSpace(text.front())) text.remove_prefix(1);
	while (!text.empty() && isSpace(text.back())) text.remove_suffix(1);
	const bool negative = !text.empty() && text.front() == '-';
	if (!text.empty() && (negative || text.front() == '+')) text.remove_prefix(1);
	// As in NumberParser, a digit follows the sign, and ',' thousand separators are skipped.
	if (!text.empty() && std::isdigit(static_cast<unsigned char>(text.front())))
	{
		std::string number(negative ? "-" : "");
		for (const char ch: text)
		{
			if (ch != ',') number.push_back(ch);
		}
		const auto isOutOfRange = [&number](auto value)
		{
			const auto [ptr, ec] = std::from_chars(number.data(), number.data() + number.size(), value);
			return ec == std::errc::result_out_of_range && ptr == number.data() + number.size();
		};
		if ((std::is_signed_v<To> || negative) ? isOutOfRange(Int64{0}) : isOutOfRange(UInt64{0}))
			throw RangeException("string -> " + Poco::demangle<To>(), str);
	}
	throw SyntaxException("string -> " + Poco::demangle<To>(), str);
}


template <typename To>
[[nodiscard]] To parseNumber(const std::string& str)
	/// Parses str with NumberParser and converts the result to To with convertNumber():
	/// an integer at 64 bits of the signedness of To (a negative number for an unsigned
	/// To as Int64, so that -0 converts to 0), a floating-point number as double.
	///
	/// Throws a SyntaxException if str is not a number, and a RangeException
	/// if the number does not fit into To.
{
	static_assert(NumericValue<To>, "parseNumber() requires a numeric type");

	if constexpr (std::is_floating_point_v<To>)
	{
		return convertNumber<To>(NumberParser::parseFloat(str));
	}
	else
	{
		std::conditional_t<std::is_signed_v<To>, Int64, UInt64> value = 0;
		bool parsed = false;
		if constexpr (std::is_signed_v<To>)
			parsed = NumberParser::tryParse64(str, value);
		else
			parsed = NumberParser::tryParseUnsigned64(str, value);
		if (parsed) return convertNumber<To>(value);

		if constexpr (!std::is_signed_v<To>)
		{
			// The unsigned parse rejects every '-'.
			Int64 negative = 0;
			if (NumberParser::tryParse64(str, negative)) return convertNumber<To>(negative);
		}
		throwIntegerParseError<To>(str);
	}
}


[[nodiscard]] constexpr bool isInDateTimeRange(Int64 microseconds)
	/// Returns true if the given number of microseconds since the epoch is
	/// within the years 0 to 9999, which DateTime supports.
{
	constexpr Int64 FIRST_MICROSECONDS = -62167219200000000; // 0000-01-01T00:00:00Z
	constexpr Int64 END_MICROSECONDS = 253402300800000000; // 10000-01-01T00:00:00Z
	return microseconds >= FIRST_MICROSECONDS && microseconds < END_MICROSECONDS;
}


template <typename T>
[[nodiscard]] T timeFromEpochMicroseconds(Int64 microseconds)
	/// Returns the Timestamp, DateTime or LocalDateTime of the given number of
	/// microseconds since the epoch.
	///
	/// Throws a RangeException for a DateTime or LocalDateTime outside the
	/// years 0 to 9999, which DateTime supports.
{
	if constexpr (!std::is_same_v<T, Timestamp>)
	{
		if (!isInDateTimeRange(microseconds))
			throwRangeException<T>(microseconds);
	}
	return T(Timestamp(microseconds));
}


template <typename T>
[[nodiscard]] T parseTimeValue(const std::string& str)
	/// Parses str as an ISO 8601 date and time with optional fractional seconds
	/// and returns it as a Timestamp, DateTime or LocalDateTime. A DateTime or
	/// Timestamp is the UTC time of str; a LocalDateTime keeps the time zone
	/// offset of str.
	///
	/// Throws a BadCastException if str is not such a date and time, and a
	/// RangeException if its UTC time is outside the years 0 to 9999.
{
	DateTime dateTime;
	int tzd = 0;
	if (!DateTimeParser::tryParse(DateTimeFormat::ISO8601_FRAC_FORMAT, str, dateTime, tzd))
		throw BadCastException("string -> " + Poco::demangle<T>());

	// The offset can move a time near the ends of the range of DateTime out of it.
	if (!isInDateTimeRange(dateTime.timestamp().epochMicroseconds() - tzd * Timespan::SECONDS))
		throw RangeException("string -> " + Poco::demangle<T>(), str);

	if constexpr (std::is_same_v<T, LocalDateTime>)
	{
		return LocalDateTime(tzd, dateTime, false);
	}
	else
	{
		dateTime.makeUTC(tzd);
		if constexpr (std::is_same_v<T, Timestamp>)
			return dateTime.timestamp();
		else
			return dateTime;
	}
}


template <typename T>
[[nodiscard]] std::string formatTimeValue(const T& value)
	/// Formats a Timestamp, DateTime or LocalDateTime in the ISO 8601 format,
	/// with fractional seconds if they are not zero.
{
	bool hasFraction = false;
	if constexpr (std::is_same_v<T, Timestamp>)
		hasFraction = value.epochMicroseconds() % Timestamp::resolution() != 0;
	else
		hasFraction = value.millisecond() != 0 || value.microsecond() != 0;
	return DateTimeFormatter::format(value, hasFraction ? DateTimeFormat::ISO8601_FRAC_FORMAT : DateTimeFormat::ISO8601_FORMAT);
}


struct ElementCursor
	/// The position of an iterator over the elements of a Var (see VarHolder::moveCursor()).
	/// For a container without access by position in constant time, it also keeps
	/// the container's iterator, so that stepping through the container takes constant time.
{
	enum class State: unsigned char
	{
		UNSET,    /// VarHolder::moveCursor() has not been called yet.
		POSITION, /// The position is enough to access the element.
		ITERATOR  /// iterator holds the container's const_iterator at position.
	};

	static constexpr std::size_t ITERATOR_SIZE = 2 * sizeof(void*);
		/// The size of the largest container iterator that the cursor keeps.

	State state = State::UNSET;
	std::size_t position = 0;
	std::array<std::byte, ITERATOR_SIZE> iterator{};
};


template <typename It>
[[nodiscard]] constexpr bool keepsIterator()
	/// Returns true if an ElementCursor keeps a container iterator of type It: an
	/// iterator without random access that fits into the cursor and can be copied
	/// as bytes (debug iterators of some standard libraries cannot).
{
	return !std::is_base_of_v<std::random_access_iterator_tag, typename std::iterator_traits<It>::iterator_category> &&
		std::is_trivially_copyable_v<It> && sizeof(It) <= ElementCursor::ITERATOR_SIZE;
}


template <typename C>
void moveCursor(const C& container, ElementCursor& cursor, std::size_t position)
	/// Moves the cursor of an iterator over container to position, which is at most
	/// the size of the container. Implements VarHolder::moveCursor() for a container.
{
	using ConstIterator = decltype(container.begin());
	if constexpr (keepsIterator<ConstIterator>())
	{
		ConstIterator it;
		if (cursor.state == ElementCursor::State::ITERATOR)
		{
			std::memcpy(&it, cursor.iterator.data(), sizeof(it));
			std::advance(it, static_cast<std::ptrdiff_t>(position) - static_cast<std::ptrdiff_t>(cursor.position));
		}
		else if (position <= container.size() / 2)
		{
			it = std::next(container.begin(), static_cast<std::ptrdiff_t>(position));
		}
		else
		{
			it = std::prev(container.end(), static_cast<std::ptrdiff_t>(container.size() - position));
		}
		std::memcpy(cursor.iterator.data(), &it, sizeof(it));
		cursor.state = ElementCursor::State::ITERATOR;
	}
	else
	{
		cursor.state = ElementCursor::State::POSITION;
	}
	cursor.position = position;
}


template <typename C>
[[nodiscard]] auto cursorIterator(const C& container, const ElementCursor& cursor, std::size_t position)
	/// Returns the iterator to the element of container at position, which is less
	/// than the size of the container. Uses the iterator that the cursor keeps
	/// if it is at position.
{
	using ConstIterator = decltype(container.begin());
	if constexpr (keepsIterator<ConstIterator>())
	{
		if (cursor.state == ElementCursor::State::ITERATOR && cursor.position == position)
		{
			ConstIterator it;
			std::memcpy(&it, cursor.iterator.data(), sizeof(it));
			return it;
		}
	}
	return std::next(container.begin(), static_cast<std::ptrdiff_t>(position));
}


} // namespace Impl


class Foundation_API VarHolder
	/// Interface for a data holder used by the Var class.
	/// Provides methods to convert between data types.
	/// Only data types for which VarHolder specialization exists are supported.
	///
	/// Provided are specializations for all C++ built-in types with addition of
	/// std::string, Poco::UTF16String, DateTime, LocalDateTime, Timestamp, std::vector<Var> and DynamicStruct.
	///
	/// Additional types can be supported by adding specializations. When implementing specializations,
	/// the only condition is that they reside in Poco namespace and implement the pure virtual functions
	/// clone() and type().
	///
	/// A specialization whose destructor does nothing but destroy its value may declare
	/// "using DestroysOnlyValue = VarHolderImpl;": for a trivially destructible value,
	/// Var then reuses the storage without calling the destructor.
	///
	/// Var recognizes the holders of the types in ValueTypes by a type id instead
	/// of by type(). A specialization in another library declares its type id as
	/// "static constexpr unsigned char TYPE_ID", in the range of its library
	/// (see Poco::Impl::JSON_TYPE_ID_BASE), together with
	/// "using TypeIdHolder = VarHolderImpl;" (see Placeholder::holderTypeId()).
	///
	/// A specialization for a container of Var overrides size(), at() and element(),
	/// and moveCursor() if element() takes linear time.
	///
	/// Those conversions that are not implemented shall fail back to this base
	/// class implementation. All the convert() function overloads in this class
	/// throw BadCastException.
{
public:
	using ArrayValueType = Var;

	using ValueTypes = TypeList<bool, char, signed char, unsigned char, short, unsigned short, int, unsigned,
		long, unsigned long, long long, unsigned long long, float, double, long double,
		std::string, UTF16String, DateTime, LocalDateTime, Timestamp, UUID,
		std::vector<Var>, std::list<Var>, std::deque<Var>,
		Struct<std::string, std::map<std::string, Var, std::less<>>, std::set<std::string, std::less<>>>,
		Struct<int, std::map<int, Var, std::less<>>, std::set<int, std::less<>>>,
		Pair<std::string>, Pair<int>>;
		/// The value types that Var identifies by a type id (see Placeholder::holderTypeId()).
		/// The ordered Struct types, which cannot be named here, follow them (see Struct.h).

	virtual ~VarHolder() = default;
		/// Destroys the VarHolder.

	[[nodiscard]] virtual VarHolder* clone(Placeholder<VarHolder>* pHolder) const = 0;
		/// Implementation must implement this function to
		/// deep-copy the VarHolder.
		/// If small object optimization is enabled (i.e. if
		/// POCO_NO_SOO is not defined), VarHolder will be
		/// instantiated in-place if the Placeholder can
		/// store it in its local buffer (see Placeholder).

	// GCC 12 rejects a dependent noexcept on an override unless the base states noexcept(false).
	virtual VarHolder* moveTo(Placeholder<VarHolder>* pVarHolder) noexcept(false);
		/// Moves the held value into a new VarHolder in pVarHolder
		/// and returns it. The value of this VarHolder is valid but
		/// unspecified afterwards.
		///
		/// The default implementation copies the value with clone().
		/// A VarHolder that keeps it is stored in the local buffer of the
		/// Placeholder only if its value type is nothrow copy constructible,
		/// and its clone() must then not throw; otherwise it is stored on the
		/// heap, and moveTo() is not called. A specialization whose value can
		/// be moved without an exception overrides it as noexcept, so that its
		/// VarHolder can be stored locally.

	virtual bool assignFrom(const VarHolder& source);
		/// Replaces the held value with a copy of the value of source and
		/// returns true, if this VarHolder can do so in place and the
		/// assignment has no effect if it throws. Returns false without a
		/// change otherwise. The default implementation returns false.
		/// Requires that source holds the same value type as this VarHolder.

	virtual bool assignNumber(const VarHolder& number);
		/// Replaces the held number with the number held by number, converted
		/// to the type held as convert() converts it, and returns true. Returns
		/// false without a change if this VarHolder holds no number or cannot
		/// convert to its type. The default implementation returns false.
		/// Requires that number holds an Int64, a UInt64, a double or a long double.
		///
		/// Throws a RangeException if the number does not fit; the held
		/// number is unchanged then.

	[[nodiscard]] virtual const std::type_info& type() const = 0;
		/// Implementation must return the type information
		/// (typeid) for the stored content.

	virtual void convert(Int8& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

	virtual void convert(Int16& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

	virtual void convert(Int32& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

	virtual void convert(Int64& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

	virtual void convert(UInt8& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

	virtual void convert(UInt16& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

	virtual void convert(UInt32& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

	virtual void convert(UInt64& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

	virtual void convert(DateTime& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

	virtual void convert(LocalDateTime& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

	virtual void convert(Timestamp& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

	virtual void convert(UUID& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

#ifndef POCO_INT64_IS_LONG

	void convert(long& val) const;
		/// Calls convert(Int64) or convert(Int32), whichever has the width of long.

	void convert(unsigned long& val) const;
		/// Calls convert(UInt64) or convert(UInt32), whichever has the width of unsigned long.

#else

	virtual void convert(long long& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

	virtual void convert(unsigned long long & val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

#endif

	virtual void convert(bool& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

	virtual void convert(float& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

	virtual void convert(double& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

	virtual void convert(char& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

	virtual void convert(std::string& val) const;
		/// Throws BadCastException. Must be overridden in a type
		/// specialization in order to support the conversion.

	virtual void convert(Poco::UTF16String& val) const;
	/// Throws BadCastException. Must be overridden in a type
	/// specialization in order to support the conversion.

	virtual void appendJSON(std::string& json) const;
		/// Appends the value in JSON format to json (see Var::toString(const Var&)).
		///
		/// The default implementation appends the conversion to std::string.
		/// A specialization whose value is a JSON string, number, array or
		/// object overrides it.

	[[nodiscard]] virtual bool isArray() const;
		/// Returns false. Must be overridden by a type
		/// specialization that holds an array.

	[[nodiscard]] virtual bool isVector() const;
		/// Returns false. Must be properly overridden in a type
		/// specialization in order to support the diagnostic.

	[[nodiscard]] virtual bool isList() const;
		/// Returns false. Must be properly overridden in a type
		/// specialization in order to support the diagnostic.

	[[nodiscard]] virtual bool isDeque() const;
		/// Returns false. Must be properly overridden in a type
		/// specialization in order to support the diagnostic.

	[[nodiscard]] virtual bool isStruct() const;
		/// Returns false. Must be properly overridden in a type
		/// specialization in order to support the diagnostic.

	[[nodiscard]] virtual bool isOrdered() const;
		/// Returns false. Must be properly overridden in a type
		/// specialization in order to support the diagnostic.

	[[nodiscard]] virtual bool isInteger() const;
		/// Returns false. Must be properly overridden in a type
		/// specialization in order to support the diagnostic.

	[[nodiscard]] virtual bool isSigned() const;
		/// Returns false. Must be properly overridden in a type
		/// specialization in order to support the diagnostic.

	[[nodiscard]] virtual bool isNumeric() const;
		/// Returns false. Must be properly overridden in a type
		/// specialization in order to support the diagnostic.

	[[nodiscard]] virtual bool isBoolean() const;
		/// Returns false. Must be properly overridden in a type
		/// specialization in order to support the diagnostic.

	[[nodiscard]] virtual bool isString() const;
		/// Returns false. Must be properly overridden in a type
		/// specialization in order to support the diagnostic.

	[[nodiscard]] virtual bool isDate() const;
		/// Returns false. Must be properly overridden in a type
		/// specialization in order to support the diagnostic.

	[[nodiscard]] virtual bool isTime() const;
		/// Returns false. Must be properly overridden in a type
		/// specialization in order to support the diagnostic.

	[[nodiscard]] virtual bool isDateTime() const;
		/// Returns false. Must be properly overridden in a type
		/// specialization in order to support the diagnostic.

	[[nodiscard]] virtual bool isUUID() const;
		/// Returns false. Must be properly overridden in a type
		/// specialization in order to support the diagnostic.

	[[nodiscard]] virtual std::size_t size() const;
		/// Returns 1 iff Var is not empty or this function overridden.

	[[nodiscard]] virtual Var& at(std::size_t index);
		/// Returns the element at index of an array, or the member with the key
		/// index of a struct with integer keys, which is inserted if it is missing.
		///
		/// Throws InvalidAccessException if the value is not such a container,
		/// RangeException if index is out of the range of an array.

	[[nodiscard]] virtual const Var& at(std::size_t index) const;
		/// Returns the element at index of an array, or the member with the key
		/// index of a struct with integer keys.
		///
		/// Throws InvalidAccessException if the value is not such a container,
		/// RangeException if index is out of the range of an array,
		/// NotFoundException if the struct has no such member.

	[[nodiscard]] virtual Var& at(std::string_view name);
		/// Returns the member with the given name of a struct with string keys,
		/// which is inserted if it is missing.
		///
		/// Throws InvalidAccessException if the value is not such a struct.

	[[nodiscard]] virtual const Var& at(std::string_view name) const;
		/// Returns the member with the given name of a struct with string keys.
		///
		/// Throws InvalidAccessException if the value is not such a struct,
		/// NotFoundException if the struct has no such member.

	virtual void moveCursor(Impl::ElementCursor& cursor, std::size_t position) const;
		/// Moves the cursor of an iterator over the elements (see element()) to
		/// position, which is at most size(). The default implementation sets the
		/// position; a container whose element() takes linear time keeps its
		/// iterator in the cursor (see Impl::moveCursor()).

	[[nodiscard]] virtual const Var* element(const Impl::ElementCursor& cursor, std::size_t position) const;
		/// Returns the element at position in the iteration order: the elements of
		/// an array, the member values of a struct in the order of its iterator.
		/// Uses the cursor if moveCursor() has moved it to position.
		///
		/// Returns nullptr if position is not less than size() or the value is not
		/// a container. The default implementation returns nullptr.
		///
		/// Throws InvalidAccessException for a container whose elements are not Var.

	[[nodiscard]] virtual Var* element(const Impl::ElementCursor& cursor, std::size_t position);
		/// Returns the element at position like the const overload, for writing.
		///
		/// The default implementation returns the element of the const overload.
		/// A container that must know about changes of its elements, for example
		/// to rebuild a cached conversion, overrides it.

protected:
	VarHolder() = default;
		/// Creates the VarHolder.

	void appendStringAsJSON(std::string& json) const;
		/// Appends the conversion to std::string as a JSON string to json.

	template <typename T>
	[[nodiscard]] VarHolder* cloneHolder(Placeholder<VarHolder>* pVarHolder, const T& val) const
		/// Instantiates value holder wrapper.
		///
		/// Called from clone() member function of the implementation.
		///
		/// When the small object optimization is enabled (POCO_NO_SOO not
		/// defined), if the Placeholder cannot store the wrapper in
		/// its local buffer (see Placeholder), holder is instantiated on
		/// the heap, otherwise it is instantiated in-place (in the
		/// pre-allocated buffer inside the holder).
	{
		poco_check_ptr (pVarHolder);
		return pVarHolder->assign<VarHolderImpl<T>, T>(val);
	}

	template <typename T>
	[[nodiscard]] VarHolder* moveHolder(Placeholder<VarHolder>* pVarHolder, T& val)
		/// Instantiates value holder wrapper from val, which is moved.
		///
		/// Called from moveTo() member function of the implementation.
	{
		poco_assert_dbg (pVarHolder != nullptr);
		return pVarHolder->emplace<VarHolderImpl<T>, T>(std::move(val));
	}
};


//
// inlines
//


inline VarHolder* VarHolder::moveTo(Placeholder<VarHolder>* pVarHolder) noexcept(false)
{
	return clone(pVarHolder);
}


inline bool VarHolder::assignFrom(const VarHolder& /*source*/)
{
	return false;
}


inline bool VarHolder::assignNumber(const VarHolder& /*number*/)
{
	return false;
}


inline void VarHolder::convert(Int8& /*val*/) const
{
	throw BadCastException("Can not convert to Int8");
}


inline void VarHolder::convert(Int16& /*val*/) const
{
	throw BadCastException("Can not convert to Int16");
}


inline void VarHolder::convert(Int32& /*val*/) const
{
	throw BadCastException("Can not convert to Int32");
}


inline void VarHolder::convert(Int64& /*val*/) const
{
	throw BadCastException("Can not convert to Int64");
}


inline void VarHolder::convert(UInt8& /*val*/) const
{
	throw BadCastException("Can not convert to UInt8");
}


inline void VarHolder::convert(UInt16& /*val*/) const
{
	throw BadCastException("Can not convert to UInt16");
}


inline void VarHolder::convert(UInt32& /*val*/) const
{
	throw BadCastException("Can not convert to UInt32");
}


inline void VarHolder::convert(UInt64& /*val*/) const
{
	throw BadCastException("Can not convert to UInt64");
}


inline void VarHolder::convert(DateTime& /*val*/) const
{
	throw BadCastException("Can not convert to DateTime");
}


inline void VarHolder::convert(LocalDateTime& /*val*/) const
{
	throw BadCastException("Can not convert to LocalDateTime");
}


inline void VarHolder::convert(Timestamp& /*val*/) const
{
	throw BadCastException("Can not convert to Timestamp");
}


inline void VarHolder::convert(UUID& /*val*/) const
{
	throw BadCastException("Can not convert to UUID");
}


#ifndef POCO_INT64_IS_LONG


inline void VarHolder::convert(long& val) const
{
	std::conditional_t<sizeof(long) == sizeof(Int64), Int64, Int32> tmp = 0;
	convert(tmp);
	val = static_cast<long>(tmp);
}


inline void VarHolder::convert(unsigned long& val) const
{
	std::conditional_t<sizeof(unsigned long) == sizeof(UInt64), UInt64, UInt32> tmp = 0;
	convert(tmp);
	val = static_cast<unsigned long>(tmp);
}


#else


inline void VarHolder::convert(long long& /*val*/) const
{
	throw BadCastException("Can not convert to long long");
}


inline void VarHolder::convert(unsigned long long& /*val*/) const
{
	throw BadCastException("Can not convert to unsigned long long");
}


#endif


inline void VarHolder::convert(bool& /*val*/) const
{
	throw BadCastException("Can not convert to bool");
}


inline void VarHolder::convert(float& /*val*/) const
{
	throw BadCastException("Can not convert to float");
}


inline void VarHolder::convert(double& /*val*/) const
{
	throw BadCastException("Can not convert to double");
}


inline void VarHolder::convert(char& /*val*/) const
{
	throw BadCastException("Can not convert to char");
}


inline void VarHolder::convert(std::string& /*val*/) const
{
	throw BadCastException("Can not convert to std::string");
}


inline void VarHolder::convert(Poco::UTF16String& /*val*/) const
{
	throw BadCastException("Can not convert to Poco::UTF16String");
}


inline void VarHolder::appendJSON(std::string& json) const
{
	std::string text;
	convert(text);
	json.append(text);
}


inline void VarHolder::appendStringAsJSON(std::string& json) const
{
	std::string text;
	convert(text);
	json.append(Poco::toJSON(text));
}


inline bool VarHolder::isArray() const
{
	return false;
}


inline bool VarHolder::isVector() const
{
	return false;
}


inline bool VarHolder::isList() const
{
	return false;
}


inline bool VarHolder::isDeque() const
{
	return false;
}


inline bool VarHolder::isStruct() const
{
	return false;
}


inline bool VarHolder::isOrdered() const
{
	return false;
}


inline bool VarHolder::isInteger() const
{
	return false;
}


inline bool VarHolder::isSigned() const
{
	return false;
}


inline bool VarHolder::isNumeric() const
{
	return false;
}


inline bool VarHolder::isBoolean() const
{
	return false;
}


inline bool VarHolder::isString() const
{
	return false;
}


inline bool VarHolder::isDate() const
{
	return false;
}


inline bool VarHolder::isTime() const
{
	return false;
}


inline bool VarHolder::isDateTime() const
{
	return false;
}


inline bool VarHolder::isUUID() const
{
	return false;
}


inline std::size_t VarHolder::size() const
{
	return 1u;
}


inline Var& VarHolder::at(std::size_t /*index*/)
{
	throw InvalidAccessException("Not a container.");
}


inline const Var& VarHolder::at(std::size_t /*index*/) const
{
	throw InvalidAccessException("Not a container.");
}


inline Var& VarHolder::at(std::string_view /*name*/)
{
	throw InvalidAccessException("Not a struct.");
}


inline const Var& VarHolder::at(std::string_view /*name*/) const
{
	throw InvalidAccessException("Not a struct.");
}


inline void VarHolder::moveCursor(Impl::ElementCursor& cursor, std::size_t position) const
{
	cursor.state = Impl::ElementCursor::State::POSITION;
	cursor.position = position;
}


inline const Var* VarHolder::element(const Impl::ElementCursor& /*cursor*/, std::size_t /*position*/) const
{
	return nullptr;
}


inline Var* VarHolder::element(const Impl::ElementCursor& cursor, std::size_t position)
{
	return const_cast<Var*>(std::as_const(*this).element(cursor, position));
}


template <typename T>
class VarHolderImpl: public VarHolder
	/// Template based implementation of a VarHolder.
	/// This class provides type storage for user-defined types
	/// that do not have VarHolderImpl specialization.
	///
	/// The actual conversion work happens in the template specializations
	/// of this class.
	///
	/// VarHolderImpl throws following exceptions:
	///		BadCastException (if the requested conversion is not implemented)
	///		RangeException (if an attempt is made to assign a numeric value outside of the target min/max limits
	///		SyntaxException (if an attempt is made to convert a string containing non-numeric characters to number)
	///
	/// In order to support efficient direct extraction of the held value,
	/// all specializations must additionally implement a public member function:
	///
	///     const T& value() const
	///
	/// returning a const reference to the actual stored value.
{
public:
	VarHolderImpl(const T& val): _val(val)
	{
	}

	explicit VarHolderImpl(T&& val): _val(std::move(val))
	{
	}

	~VarHolderImpl() override = default;

	using DestroysOnlyValue = VarHolderImpl; /// The destructor destroys only the value.

	VarHolderImpl() = delete;
	VarHolderImpl(const VarHolderImpl&) = delete;
	VarHolderImpl& operator=(const VarHolderImpl&) = delete;

	const std::type_info& type() const override
	{
		return typeid(T);
	}

	VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _val);
	}

	VarHolder* moveTo(Placeholder<VarHolder>* pVarHolder) noexcept(std::is_nothrow_move_constructible_v<T> || std::is_nothrow_copy_constructible_v<T>) override
	{
		// A throwing move is used only if the copy can throw as well;
		// such a holder is stored on the heap, where moveTo() is not called.
		if constexpr (std::is_nothrow_move_constructible_v<T> ||
			(std::is_move_constructible_v<T> && !std::is_nothrow_copy_constructible_v<T>))
			return moveHolder(pVarHolder, _val);
		else
			return clone(pVarHolder);
	}

	[[nodiscard]] const T& value() const
	{
		return _val;
	}

private:
	T _val;
};


namespace Impl {


template <typename T>
concept ConversionTarget = requires (const VarHolder& holder, T& value) { holder.convert(value); };
	/// A type to which VarHolder::convert() converts.


} // namespace Impl


template <Impl::NumericValue T>
class VarHolderImpl<T>: public VarHolder
	/// The VarHolder for the arithmetic types other than bool and the character types.
	/// It converts to the other arithmetic types with Impl::convertNumber().
	/// An integer also converts to the time values as microseconds since the epoch.
{
public:
	explicit VarHolderImpl(T val): _val(val)
	{
	}

	~VarHolderImpl() override = default;

	using DestroysOnlyValue = VarHolderImpl; /// The destructor destroys only the value.

	VarHolderImpl() = delete;
	VarHolderImpl(const VarHolderImpl&) = delete;
	VarHolderImpl& operator=(const VarHolderImpl&) = delete;

	const std::type_info& type() const override
	{
		return typeid(T);
	}

	void convert(Int8& val) const override
	{
		val = Impl::convertNumber<Int8>(_val);
	}

	void convert(Int16& val) const override
	{
		val = Impl::convertNumber<Int16>(_val);
	}

	void convert(Int32& val) const override
	{
		val = Impl::convertNumber<Int32>(_val);
	}

	void convert(Int64& val) const override
	{
		val = Impl::convertNumber<Int64>(_val);
	}

	void convert(UInt8& val) const override
	{
		val = Impl::convertNumber<UInt8>(_val);
	}

	void convert(UInt16& val) const override
	{
		val = Impl::convertNumber<UInt16>(_val);
	}

	void convert(UInt32& val) const override
	{
		val = Impl::convertNumber<UInt32>(_val);
	}

	void convert(UInt64& val) const override
	{
		val = Impl::convertNumber<UInt64>(_val);
	}

#ifdef POCO_INT64_IS_LONG

	void convert(long long& val) const override
	{
		val = Impl::convertNumber<long long>(_val);
	}

	void convert(unsigned long long& val) const override
	{
		val = Impl::convertNumber<unsigned long long>(_val);
	}

#endif

	void convert(bool& val) const override
	{
		val = Impl::convertNumber<bool>(_val);
	}

	void convert(float& val) const override
	{
		val = Impl::convertNumber<float>(_val);
	}

	void convert(double& val) const override
	{
		val = Impl::convertNumber<double>(_val);
	}

	void convert(char& val) const override
	{
		val = Impl::convertNumber<char>(_val);
	}

	void convert(std::string& val) const override
	{
		// NumberFormatter has no overload for long double.
		if constexpr (FORMATS_WITH_TO_CHARS)
		{
			val.clear();
			appendLongDouble(val);
		}
		else if constexpr (std::is_same_v<T, long double>)
		{
			val = NumberFormatter::format(Impl::convertNumber<double>(_val));
		}
		else
		{
			val = NumberFormatter::format(_val);
		}
	}

	void convert(Poco::UTF16String& val) const override
	{
		std::string str;
		convert(str);
		UnicodeConverter::convert(str, val);
	}

	void appendJSON(std::string& json) const override
	{
		if constexpr (std::is_floating_point_v<T>)
		{
			// JSON has no NaN and no infinity.
			if (!std::isfinite(_val))
			{
				json.append("null");
				return;
			}
			// A negative zero is written as 0, as JSON.stringify() writes it: the output
			// must not depend on the platform, and "-0" would parse as the integer 0.
			if (_val == 0)
			{
				json.push_back('0');
				return;
			}
		}
		if constexpr (FORMATS_WITH_TO_CHARS)
			appendLongDouble(json);
		else if constexpr (std::is_same_v<T, long double>)
			NumberFormatter::append(json, Impl::convertNumber<double>(_val));
		else
			NumberFormatter::append(json, _val);
	}

	void convert(DateTime& val) const override
	{
		if constexpr (HOLDS_EPOCH_MICROSECONDS)
			val = Impl::timeFromEpochMicroseconds<DateTime>(Impl::convertNumber<Int64>(_val));
		else
			VarHolder::convert(val);
	}

	void convert(LocalDateTime& val) const override
	{
		if constexpr (HOLDS_EPOCH_MICROSECONDS)
			val = Impl::timeFromEpochMicroseconds<LocalDateTime>(Impl::convertNumber<Int64>(_val));
		else
			VarHolder::convert(val);
	}

	void convert(Timestamp& val) const override
	{
		if constexpr (HOLDS_EPOCH_MICROSECONDS)
			val = Impl::timeFromEpochMicroseconds<Timestamp>(Impl::convertNumber<Int64>(_val));
		else
			VarHolder::convert(val);
	}

	VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _val);
	}

	VarHolder* moveTo(Placeholder<VarHolder>* pVarHolder) noexcept override
	{
		return moveHolder(pVarHolder, _val);
	}

	bool assignNumber(const VarHolder& number) override
	{
		// There is no convert(long double&); arithmetic with a long double gives a long double anyway.
		if constexpr (Impl::ConversionTarget<T>)
		{
			T value = 0;
			number.convert(value);
			_val = value;
			return true;
		}
		else
		{
			return false;
		}
	}

	[[nodiscard]] const T& value() const
	{
		return _val;
	}

	bool isInteger() const override
	{
		return Impl::isIntegerType<T>();
	}

	bool isSigned() const override
	{
		return Impl::isSignedType<T>();
	}

	bool isNumeric() const override
	{
		return Impl::isNumericType<T>();
	}

private:
	static constexpr bool HOLDS_EPOCH_MICROSECONDS = std::is_integral_v<T>;

#ifdef POCO_HAS_LONG_DOUBLE_CHARCONV
	static constexpr bool FORMATS_WITH_TO_CHARS =
		std::is_same_v<T, long double> && std::numeric_limits<long double>::digits > std::numeric_limits<double>::digits;
#else
	static constexpr bool FORMATS_WITH_TO_CHARS = false;
#endif

	void appendLongDouble([[maybe_unused]] std::string& str) const
		/// Appends the value in the notation of a double of the same magnitude,
		/// with the digits that convert back to the same long double.
		/// Called only if FORMATS_WITH_TO_CHARS is true.
	{
#ifdef POCO_HAS_LONG_DOUBLE_CHARCONV
		char buffer[POCO_MAX_FLT_STRING_LEN];
		longDoubleToStr(buffer, POCO_MAX_FLT_STRING_LEN, _val);
		str.append(buffer);
#endif
	}

	T _val;
};


template <Impl::EnumValue T>
class VarHolderImpl<T>: public VarHolder
	/// The VarHolder for enumeration types. It converts the value as its
	/// underlying type, with Impl::convertNumber().
{
public:
	explicit VarHolderImpl(T val): _val(val)
	{
	}

	~VarHolderImpl() override = default;

	using DestroysOnlyValue = VarHolderImpl; /// The destructor destroys only the value.

	VarHolderImpl() = delete;
	VarHolderImpl(const VarHolderImpl&) = delete;
	VarHolderImpl& operator=(const VarHolderImpl&) = delete;

	const std::type_info& type() const override
	{
		return typeid(T);
	}

	void convert(Int8& val) const override
	{
		val = Impl::convertNumber<Int8>(underlyingValue());
	}

	void convert(Int16& val) const override
	{
		val = Impl::convertNumber<Int16>(underlyingValue());
	}

	void convert(Int32& val) const override
	{
		val = Impl::convertNumber<Int32>(underlyingValue());
	}

	void convert(Int64& val) const override
	{
		val = Impl::convertNumber<Int64>(underlyingValue());
	}

	void convert(UInt8& val) const override
	{
		val = Impl::convertNumber<UInt8>(underlyingValue());
	}

	void convert(UInt16& val) const override
	{
		val = Impl::convertNumber<UInt16>(underlyingValue());
	}

	void convert(UInt32& val) const override
	{
		val = Impl::convertNumber<UInt32>(underlyingValue());
	}

	void convert(UInt64& val) const override
	{
		val = Impl::convertNumber<UInt64>(underlyingValue());
	}

#ifdef POCO_INT64_IS_LONG

	void convert(long long& val) const override
	{
		val = Impl::convertNumber<long long>(underlyingValue());
	}

	void convert(unsigned long long& val) const override
	{
		val = Impl::convertNumber<unsigned long long>(underlyingValue());
	}

#endif

	void convert(bool& val) const override
	{
		val = Impl::convertNumber<bool>(underlyingValue());
	}

	void convert(float& val) const override
	{
		val = Impl::convertNumber<float>(underlyingValue());
	}

	void convert(double& val) const override
	{
		val = Impl::convertNumber<double>(underlyingValue());
	}

	void convert(char& val) const override
	{
		val = Impl::convertNumber<char>(underlyingValue());
	}

	void convert(std::string& val) const override
	{
		val = text();
	}

	void convert(Poco::UTF16String& val) const override
	{
		UnicodeConverter::convert(text(), val);
	}

	VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _val);
	}

	VarHolder* moveTo(Placeholder<VarHolder>* pVarHolder) noexcept override
	{
		return moveHolder(pVarHolder, _val);
	}

	bool assignNumber(const VarHolder& number) override
	{
		std::underlying_type_t<T> value = 0;
		number.convert(value);
		_val = static_cast<T>(value);
		return true;
	}

	[[nodiscard]] const T& value() const
	{
		return _val;
	}

	bool isInteger() const override
	{
		return Impl::isIntegerType<std::underlying_type_t<T>>();
	}

	bool isSigned() const override
	{
		return Impl::isSignedType<std::underlying_type_t<T>>();
	}

	bool isNumeric() const override
	{
		return Impl::isNumericType<std::underlying_type_t<T>>();
	}

private:
	[[nodiscard]] std::underlying_type_t<T> underlyingValue() const
	{
		return static_cast<std::underlying_type_t<T>>(_val);
	}

	[[nodiscard]] std::string text() const
		/// Formats the value as its number; an underlying char is an unsigned byte, as in convertNumber().
	{
		using Number = std::conditional_t<Impl::isSignedType<std::underlying_type_t<T>>(), Int64, UInt64>;
		return NumberFormatter::format(Impl::convertNumber<Number>(underlyingValue()));
	}

	T _val;
};


template <>
class VarHolderImpl<bool>: public VarHolder
{
public:
	VarHolderImpl(bool val): _val(val)
	{
	}

	~VarHolderImpl() override = default;

	using DestroysOnlyValue = VarHolderImpl; /// The destructor destroys only the value.
	VarHolderImpl() = delete;
	VarHolderImpl(const VarHolderImpl&) = delete;
	VarHolderImpl& operator=(const VarHolderImpl&) = delete;

	const std::type_info& type() const override
	{
		return typeid(bool);
	}

	void convert(Int8& val) const override
	{
		val = Impl::convertNumber<Int8>(_val);
	}

	void convert(Int16& val) const override
	{
		val = Impl::convertNumber<Int16>(_val);
	}

	void convert(Int32& val) const override
	{
		val = Impl::convertNumber<Int32>(_val);
	}

	void convert(Int64& val) const override
	{
		val = Impl::convertNumber<Int64>(_val);
	}

	void convert(UInt8& val) const override
	{
		val = Impl::convertNumber<UInt8>(_val);
	}

	void convert(UInt16& val) const override
	{
		val = Impl::convertNumber<UInt16>(_val);
	}

	void convert(UInt32& val) const override
	{
		val = Impl::convertNumber<UInt32>(_val);
	}

	void convert(UInt64& val) const override
	{
		val = Impl::convertNumber<UInt64>(_val);
	}

#ifdef POCO_INT64_IS_LONG

	void convert(long long& val) const override
	{
		val = Impl::convertNumber<long long>(_val);
	}

	void convert(unsigned long long& val) const override
	{
		val = Impl::convertNumber<unsigned long long>(_val);
	}

#endif

	void convert(bool& val) const override
	{
		val = _val;
	}

	void convert(float& val) const override
	{
		val = Impl::convertNumber<float>(_val);
	}

	void convert(double& val) const override
	{
		val = Impl::convertNumber<double>(_val);
	}

	void convert(char& val) const override
	{
		val = Impl::convertNumber<char>(_val);
	}

	void convert(std::string& val) const override
	{
		val = (_val ? "true" : "false");
	}

	void appendJSON(std::string& json) const override
	{
		json.append(_val ? "true" : "false");
	}

	VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _val);
	}

	VarHolder* moveTo(Placeholder<VarHolder>* pVarHolder) noexcept override
	{
		return moveHolder(pVarHolder, _val);
	}

	[[nodiscard]] const bool& value() const
	{
		return _val;
	}

	bool isArray() const override
	{
		return false;
	}

	bool isStruct() const override
	{
		return false;
	}

	bool isInteger() const override
	{
		return Impl::isIntegerType<bool>();
	}

	bool isSigned() const override
	{
		return Impl::isSignedType<bool>();
	}

	bool isNumeric() const override
	{
		return Impl::isNumericType<bool>();
	}

	bool isBoolean() const override
	{
		return true;
	}

	bool isString() const override
	{
		return false;
	}

private:
	bool _val;
};


template <>
class VarHolderImpl<char>: public VarHolder
{
public:
	VarHolderImpl(char val): _val(val)
	{
	}

	~VarHolderImpl() override = default;

	using DestroysOnlyValue = VarHolderImpl; /// The destructor destroys only the value.

	VarHolderImpl() = delete;
	VarHolderImpl(const VarHolderImpl&) = delete;
	VarHolderImpl& operator=(const VarHolderImpl&) = delete;

	const std::type_info& type() const override
	{
		return typeid(char);
	}

	void convert(Int8& val) const override
	{
		val = Impl::convertNumber<Int8>(_val);
	}

	void convert(Int16& val) const override
	{
		val = Impl::convertNumber<Int16>(_val);
	}

	void convert(Int32& val) const override
	{
		val = Impl::convertNumber<Int32>(_val);
	}

	void convert(Int64& val) const override
	{
		val = Impl::convertNumber<Int64>(_val);
	}

	void convert(UInt8& val) const override
	{
		val = Impl::convertNumber<UInt8>(_val);
	}

	void convert(UInt16& val) const override
	{
		val = Impl::convertNumber<UInt16>(_val);
	}

	void convert(UInt32& val) const override
	{
		val = Impl::convertNumber<UInt32>(_val);
	}

	void convert(UInt64& val) const override
	{
		val = Impl::convertNumber<UInt64>(_val);
	}

#ifdef POCO_INT64_IS_LONG

	void convert(long long& val) const override
	{
		val = Impl::convertNumber<long long>(_val);
	}

	void convert(unsigned long long& val) const override
	{
		val = Impl::convertNumber<unsigned long long>(_val);
	}

#endif

	void convert(bool& val) const override
	{
		val = Impl::convertNumber<bool>(_val);
	}

	void convert(float& val) const override
	{
		val = Impl::convertNumber<float>(_val);
	}

	void convert(double& val) const override
	{
		val = Impl::convertNumber<double>(_val);
	}

	void convert(char& val) const override
	{
		val = _val;
	}

	void convert(std::string& val) const override
	{
		val = std::string(1, _val);
	}

	void appendJSON(std::string& json) const override
	{
		appendStringAsJSON(json);
	}

	VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _val);
	}

	VarHolder* moveTo(Placeholder<VarHolder>* pVarHolder) noexcept override
	{
		return moveHolder(pVarHolder, _val);
	}

	[[nodiscard]] const char& value() const
	{
		return _val;
	}

	bool isArray() const override
	{
		return false;
	}

	bool isStruct() const override
	{
		return false;
	}

	// A char is a character, not a number, though it converts to numbers.
	bool isInteger() const override
	{
		return false;
	}

	bool isSigned() const override
	{
		return false;
	}

	bool isNumeric() const override
	{
		return false;
	}

	bool isBoolean() const override
	{
		return false;
	}

	bool isString() const override
	{
		return false;
	}

private:
	char _val;
};


template <>
class VarHolderImpl<std::string>: public VarHolder
{
public:
	VarHolderImpl(const char* pVal): _val(pVal)
	{
	}

	VarHolderImpl(const std::string& val) : _val(val)
	{
	}

	explicit VarHolderImpl(std::string&& val): _val(std::move(val))
	{
	}

	~VarHolderImpl() override = default;

	VarHolderImpl() = delete;
	VarHolderImpl(const VarHolderImpl&) = delete;
	VarHolderImpl& operator=(const VarHolderImpl&) = delete;

	const std::type_info& type() const override
	{
		return typeid(std::string);
	}

	void convert(Int8& val) const override
	{
		val = Impl::parseNumber<Int8>(_val);
	}

	void convert(Int16& val) const override
	{
		val = Impl::parseNumber<Int16>(_val);
	}

	void convert(Int32& val) const override
	{
		val = Impl::parseNumber<Int32>(_val);
	}

	void convert(Int64& val) const override
	{
		val = Impl::parseNumber<Int64>(_val);
	}

	void convert(UInt8& val) const override
	{
		val = Impl::parseNumber<UInt8>(_val);
	}

	void convert(UInt16& val) const override
	{
		val = Impl::parseNumber<UInt16>(_val);
	}

	void convert(UInt32& val) const override
	{
		val = Impl::parseNumber<UInt32>(_val);
	}

	void convert(UInt64& val) const override
	{
		val = Impl::parseNumber<UInt64>(_val);
	}

#ifdef POCO_INT64_IS_LONG

	void convert(long long& val) const override
	{
		val = Impl::parseNumber<long long>(_val);
	}

	void convert(unsigned long long& val) const override
	{
		val = Impl::parseNumber<unsigned long long>(_val);
	}

#endif

	void convert(bool& val) const override
	{
		if (_val.empty())
		{
			val = false;
			return;
		}

		static const std::string VAL_FALSE("false");
		static const std::string VAL_INT_FALSE("0");
		val = (_val != VAL_INT_FALSE &&
			(icompare(_val, VAL_FALSE) != 0));
	}

	void convert(float& val) const override
	{
		val = Impl::parseNumber<float>(_val);
	}

	void convert(double& val) const override
	{
		val = Impl::parseNumber<double>(_val);
	}

	void convert(char& val) const override
	{
		if (_val.empty())
			val = '\0';
		else
			val = _val[0];
	}

	void convert(std::string& val) const override
	{
		val = _val;
	}

	void convert(Poco::UTF16String& val) const override
	{
		Poco::UnicodeConverter::convert(_val, val);
	}

	void appendJSON(std::string& json) const override
	{
		json.append(Poco::toJSON(_val));
	}

	void convert(DateTime& val) const override
	{
		val = Impl::parseTimeValue<DateTime>(_val);
	}

	void convert(LocalDateTime& ldt) const override
	{
		ldt = Impl::parseTimeValue<LocalDateTime>(_val);
	}

	void convert(Timestamp& ts) const override
	{
		ts = Impl::parseTimeValue<Timestamp>(_val);
	}

	void convert(UUID& uuid) const override
	{
		uuid.parse(_val);
	}

	VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _val);
	}

	VarHolder* moveTo(Placeholder<VarHolder>* pVarHolder) noexcept override
	{
		return moveHolder(pVarHolder, _val);
	}

	bool assignFrom(const VarHolder& source) override
	{
		// A member function of basic_string that throws has no effect on the string.
		poco_assert_dbg (source.type() == type());
		_val = static_cast<const VarHolderImpl&>(source)._val;
		return true;
	}

	[[nodiscard]] const std:: string& value() const
	{
		return _val;
	}

	bool isString() const override
	{
		return true;
	}

	[[nodiscard]] std::size_t size() const override
	{
		return _val.length();
	}

	char& operator[](std::string::size_type n)
	{
		if (n < size()) return _val.operator[](n);

		throw RangeException("String index out of range");
	}

	const char& operator[](std::string::size_type n) const
	{
		if (n < size()) return _val.operator[](n);

		throw RangeException("String index out of range");
	}

private:
	std::string _val;
};


template <>
class VarHolderImpl<UTF16String>: public VarHolder
{
public:
	VarHolderImpl(const char* pVal) : _val(Poco::UnicodeConverter::to<UTF16String>(pVal))
	{
	}

	VarHolderImpl(const Poco::UTF16String& val) : _val(val)
	{
	}

	explicit VarHolderImpl(Poco::UTF16String&& val): _val(std::move(val))
	{
	}

	~VarHolderImpl() override = default;

	VarHolderImpl() = delete;
	VarHolderImpl(const VarHolderImpl&) = delete;
	VarHolderImpl& operator=(const VarHolderImpl&) = delete;

	const std::type_info& type() const override
	{
		return typeid(Poco::UTF16String);
	}

	void convert(Int8& val) const override
	{
		val = Impl::parseNumber<Int8>(toStdString());
	}

	void convert(Int16& val) const override
	{
		val = Impl::parseNumber<Int16>(toStdString());
	}

	void convert(Int32& val) const override
	{
		val = Impl::parseNumber<Int32>(toStdString());
	}

	void convert(Int64& val) const override
	{
		val = Impl::parseNumber<Int64>(toStdString());
	}

	void convert(UInt8& val) const override
	{
		val = Impl::parseNumber<UInt8>(toStdString());
	}

	void convert(UInt16& val) const override
	{
		val = Impl::parseNumber<UInt16>(toStdString());
	}

	void convert(UInt32& val) const override
	{
		val = Impl::parseNumber<UInt32>(toStdString());
	}

	void convert(UInt64& val) const override
	{
		val = Impl::parseNumber<UInt64>(toStdString());
	}

#ifdef POCO_INT64_IS_LONG

	void convert(long long& val) const override
	{
		val = Impl::parseNumber<long long>(toStdString());
	}

	void convert(unsigned long long& val) const override
	{
		val = Impl::parseNumber<unsigned long long>(toStdString());
	}

#endif

	void convert(bool& val) const override
	{
		static const std::string VAL_FALSE("false");
		static const std::string VAL_INT_FALSE("0");

		if (_val.empty())
		{
			val = false;
			return;
		}

		std::string str;
		UnicodeConverter::convert(_val, str);
		val = (str != VAL_INT_FALSE &&
			(icompare(str, VAL_FALSE) != 0));
	}

	void convert(float& val) const override
	{
		val = Impl::parseNumber<float>(toStdString());
	}

	void convert(double& val) const override
	{
		val = Impl::parseNumber<double>(toStdString());
	}

	void convert(char& val) const override
	{
		if (_val.empty())
			val = '\0';
		else
		{
			std::string s;
			UnicodeConverter::convert(_val, s);
			val = s[0];
		}
	}

	void convert(Poco::UTF16String& val) const override
	{
		val = _val;
	}

	void convert(std::string& val) const override
	{
		UnicodeConverter::convert(_val, val);
	}

	void appendJSON(std::string& json) const override
	{
		appendStringAsJSON(json);
	}

	void convert(DateTime& val) const override
	{
		val = Impl::parseTimeValue<DateTime>(toStdString());
	}

	void convert(LocalDateTime& ldt) const override
	{
		ldt = Impl::parseTimeValue<LocalDateTime>(toStdString());
	}

	void convert(Timestamp& ts) const override
	{
		ts = Impl::parseTimeValue<Timestamp>(toStdString());
	}

	VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _val);
	}

	VarHolder* moveTo(Placeholder<VarHolder>* pVarHolder) noexcept override
	{
		return moveHolder(pVarHolder, _val);
	}

	bool assignFrom(const VarHolder& source) override
	{
		// A member function of basic_string that throws has no effect on the string.
		poco_assert_dbg (source.type() == type());
		_val = static_cast<const VarHolderImpl&>(source)._val;
		return true;
	}

	[[nodiscard]] const Poco::UTF16String& value() const
	{
		return _val;
	}

	bool isString() const override
	{
		return true;
	}

	[[nodiscard]] std::size_t size() const override
	{
		return _val.length();
	}

	UTF16Char& operator[](Poco::UTF16String::size_type n)
	{
		if (n < size()) return _val.operator[](n);

		throw RangeException("String index out of range");
	}

	const UTF16Char& operator[](Poco::UTF16String::size_type n) const
	{
		if (n < size()) return _val.operator[](n);

		throw RangeException("String index out of range");
	}

private:
	[[nodiscard]] std::string toStdString() const
	{
		std::string str;
		UnicodeConverter::convert(_val, str);
		return str;
	}

	Poco::UTF16String _val;
};


template <typename T>
class VarHolderImpl<std::vector<T>>: public VarHolder
{
public:
	VarHolderImpl(const std::vector<T>& val): _val(val)
	{
	}

	explicit VarHolderImpl(std::vector<T>&& val): _val(std::move(val))
	{
	}

	~VarHolderImpl() override = default;

	VarHolderImpl() = delete;
	VarHolderImpl(const VarHolderImpl&) = delete;
	VarHolderImpl& operator=(const VarHolderImpl&) = delete;

	const std::type_info& type() const override
	{
		return typeid(std::vector<T>);
	}

	void convert(std::string& val) const override
	{
		std::string json;
		Impl::containerToJSON(_val, json);
		val = std::move(json);
	}

	void appendJSON(std::string& json) const override
	{
		Impl::containerToJSON(_val, json);
	}

	VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _val);
	}

	VarHolder* moveTo(Placeholder<VarHolder>* pVarHolder) noexcept(std::is_nothrow_move_constructible_v<std::vector<T>>) override
	{
		return moveHolder(pVarHolder, _val);
	}

	const std::vector<T>& value() const
	{
		return _val;
	}

	[[nodiscard]] bool isArray() const override
	{
		return true;
	}

	bool isVector() const override
	{
		return true;
	}

	std::size_t size() const override
	{
		return _val.size();
	}

	using VarHolder::at;

	[[nodiscard]] Var& at(std::size_t index) override
	{
		return const_cast<Var&>(std::as_const(*this).at(index));
	}

	[[nodiscard]] const Var& at(std::size_t index) const override
	{
		if constexpr (std::is_same_v<T, Var>)
		{
			if (index < _val.size()) return _val[index];

			throw RangeException("List index out of range");
		}
		else throw InvalidAccessException("Not a container of Var.");
	}

	using VarHolder::element;

	[[nodiscard]] const Var* element(const Impl::ElementCursor& /*cursor*/, std::size_t position) const override
	{
		if constexpr (std::is_same_v<T, Var>)
			return (position < _val.size()) ? &_val[position] : nullptr;
		else
			throw InvalidAccessException("Not a container of Var.");
	}

private:
	std::vector<T> _val;
};


template <typename T>
class VarHolderImpl<std::list<T>>: public VarHolder
{
public:
	VarHolderImpl(const std::list<T>& val): _val(val)
	{
	}

	explicit VarHolderImpl(std::list<T>&& val): _val(std::move(val))
	{
	}

	~VarHolderImpl() override = default;

	VarHolderImpl() = delete;
	VarHolderImpl(const VarHolderImpl&) = delete;
	VarHolderImpl& operator=(const VarHolderImpl&) = delete;

	const std::type_info& type() const override
	{
		return typeid(std::list<T>);
	}

	void convert(std::string& val) const override
	{
		std::string json;
		Impl::containerToJSON(_val, json);
		val = std::move(json);
	}

	void appendJSON(std::string& json) const override
	{
		Impl::containerToJSON(_val, json);
	}

	VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _val);
	}

	VarHolder* moveTo(Placeholder<VarHolder>* pVarHolder) noexcept(std::is_nothrow_move_constructible_v<std::list<T>>) override
	{
		return moveHolder(pVarHolder, _val);
	}

	const std::list<T>& value() const
	{
		return _val;
	}

	[[nodiscard]] bool isArray() const override
	{
		return true;
	}

	bool isList() const override
	{
		return true;
	}

	std::size_t size() const override
	{
		return _val.size();
	}

	using VarHolder::at;

	[[nodiscard]] Var& at(std::size_t index) override
	{
		return const_cast<Var&>(std::as_const(*this).at(index));
	}

	[[nodiscard]] const Var& at(std::size_t index) const override
	{
		if constexpr (std::is_same_v<T, Var>)
		{
			if (index < _val.size()) return *std::next(_val.begin(), static_cast<std::ptrdiff_t>(index));

			throw RangeException("List index out of range");
		}
		else throw InvalidAccessException("Not a container of Var.");
	}

	void moveCursor(Impl::ElementCursor& cursor, std::size_t position) const override
	{
		Impl::moveCursor(_val, cursor, position);
	}

	using VarHolder::element;

	[[nodiscard]] const Var* element(const Impl::ElementCursor& cursor, std::size_t position) const override
	{
		if constexpr (std::is_same_v<T, Var>)
			return (position < _val.size()) ? &*Impl::cursorIterator(_val, cursor, position) : nullptr;
		else
			throw InvalidAccessException("Not a container of Var.");
	}

private:
	std::list<T> _val;
};


template <typename T>
class VarHolderImpl<std::deque<T>>: public VarHolder
{
public:
	VarHolderImpl(const std::deque<T>& val): _val(val)
	{
	}

	explicit VarHolderImpl(std::deque<T>&& val): _val(std::move(val))
	{
	}

	~VarHolderImpl() override = default;

	VarHolderImpl() = delete;
	VarHolderImpl(const VarHolderImpl&) = delete;
	VarHolderImpl& operator=(const VarHolderImpl&) = delete;

	const std::type_info& type() const override
	{
		return typeid(std::deque<T>);
	}

	void convert(std::string& val) const override
	{
		std::string json;
		Impl::containerToJSON(_val, json);
		val = std::move(json);
	}

	void appendJSON(std::string& json) const override
	{
		Impl::containerToJSON(_val, json);
	}

	VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _val);
	}

	VarHolder* moveTo(Placeholder<VarHolder>* pVarHolder) noexcept(std::is_nothrow_move_constructible_v<std::deque<T>>) override
	{
		return moveHolder(pVarHolder, _val);
	}

	const std::deque<T>& value() const
	{
		return _val;
	}

	[[nodiscard]] bool isArray() const override
	{
		return true;
	}

	bool isDeque() const override
	{
		return true;
	}

	std::size_t size() const override
	{
		return _val.size();
	}

	using VarHolder::at;

	[[nodiscard]] Var& at(std::size_t index) override
	{
		return const_cast<Var&>(std::as_const(*this).at(index));
	}

	[[nodiscard]] const Var& at(std::size_t index) const override
	{
		if constexpr (std::is_same_v<T, Var>)
		{
			if (index < _val.size()) return _val[index];

			throw RangeException("List index out of range");
		}
		else throw InvalidAccessException("Not a container of Var.");
	}

	using VarHolder::element;

	[[nodiscard]] const Var* element(const Impl::ElementCursor& /*cursor*/, std::size_t position) const override
	{
		if constexpr (std::is_same_v<T, Var>)
			return (position < _val.size()) ? &_val[position] : nullptr;
		else
			throw InvalidAccessException("Not a container of Var.");
	}

private:
	std::deque<T> _val;
};


template <>
class VarHolderImpl<DateTime>: public VarHolder
{
public:
	VarHolderImpl(const DateTime& val): _val(val)
	{
	}

	~VarHolderImpl() override = default;

	using DestroysOnlyValue = VarHolderImpl; /// The destructor destroys only the value.

	VarHolderImpl() = delete;
	VarHolderImpl(const VarHolderImpl&) = delete;
	VarHolderImpl& operator=(const VarHolderImpl&) = delete;

	const std::type_info& type() const override
	{
		return typeid(DateTime);
	}

	void convert(Int8 & /*val*/) const override
	{
		throw BadCastException();
	}

	void convert(Int16 & /*val*/) const override
	{
		throw BadCastException();
	}

	void convert(Int32 & /*val*/) const override
	{
		throw BadCastException();
	}

	void convert(Int64& val) const override
	{
		val = _val.timestamp().epochMicroseconds();
	}

	void convert(UInt64& val) const override
	{
		val = Impl::convertNumber<UInt64>(_val.timestamp().epochMicroseconds());
	}

#ifdef POCO_INT64_IS_LONG

	void convert(long long& val) const override
	{
		val = _val.timestamp().epochMicroseconds();
	}

	void convert(unsigned long long& val) const override
	{
		val = Impl::convertNumber<unsigned long long>(_val.timestamp().epochMicroseconds());
	}

#endif

	void convert(std::string& val) const override
	{
		val = Impl::formatTimeValue(_val);
	}

	void appendJSON(std::string& json) const override
	{
		appendStringAsJSON(json);
	}

	void convert(DateTime& val) const override
	{
		val = _val;
	}

	void convert(LocalDateTime &ldt) const override
	{
		ldt = _val.timestamp();
	}

	void convert(Timestamp &ts) const override
	{
		ts = _val.timestamp();
	}

	VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _val);
	}

	VarHolder* moveTo(Placeholder<VarHolder>* pVarHolder) noexcept override
	{
		return moveHolder(pVarHolder, _val);
	}

	const DateTime& value() const
	{
		return _val;
	}

	bool isArray() const override
	{
		return false;
	}

	bool isStruct() const override
	{
		return false;
	}

	bool isInteger() const override
	{
		return false;
	}

	bool isSigned() const override
	{
		return false;
	}

	bool isNumeric() const override
	{
		return false;
	}

	bool isBoolean() const override
	{
		return false;
	}

	bool isString() const override
	{
		return false;
	}

	bool isDate() const override
	{
		return true;
	}

	bool isTime() const override
	{
		return true;
	}

	bool isDateTime() const override
	{
		return true;
	}

	bool isUUID() const override
	{
		return false;
	}

private:
	DateTime _val;
};


template <>
class VarHolderImpl<LocalDateTime>: public VarHolder
{
public:
	VarHolderImpl(const LocalDateTime& val): _val(val)
	{
	}

	~VarHolderImpl() override = default;

	using DestroysOnlyValue = VarHolderImpl; /// The destructor destroys only the value.

	VarHolderImpl() = delete;
	VarHolderImpl(const VarHolderImpl&) = delete;
	VarHolderImpl& operator=(const VarHolderImpl&) = delete;

	const std::type_info& type() const override
	{
		return typeid(LocalDateTime);
	}

	void convert(Int64& val) const override
	{
		val = utcTimestamp().epochMicroseconds();
	}

	void convert(UInt64& val) const override {
		val = Impl::convertNumber<UInt64>(utcTimestamp().epochMicroseconds());
	}

#ifdef POCO_INT64_IS_LONG

	void convert(long long& val) const override
	{
		val = utcTimestamp().epochMicroseconds();
	}

	void convert(unsigned long long& val) const override
	{
		val = Impl::convertNumber<unsigned long long>(utcTimestamp().epochMicroseconds());
	}

#endif

	void convert(std::string& val) const override
	{
		val = Impl::formatTimeValue(_val);
	}

	void appendJSON(std::string& json) const override
	{
		appendStringAsJSON(json);
	}

	void convert(DateTime& val) const override
	{
		// The UTC time of a LocalDateTime near the end of the range of DateTime can be outside it.
		val = Impl::timeFromEpochMicroseconds<DateTime>(utcTimestamp().epochMicroseconds());
	}

	void convert(LocalDateTime &ldt) const override
	{
		ldt = _val;
	}

	void convert(Timestamp &ts) const override
	{
		ts = utcTimestamp();
	}

	VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _val);
	}

	VarHolder* moveTo(Placeholder<VarHolder>* pVarHolder) noexcept override
	{
		return moveHolder(pVarHolder, _val);
	}

	const LocalDateTime& value() const
	{
		return _val;
	}

	bool isArray() const override
	{
		return false;
	}

	bool isStruct() const override
	{
		return false;
	}

	bool isInteger() const override
	{
		return false;
	}

	bool isSigned() const override
	{
		return false;
	}

	bool isNumeric() const override
	{
		return false;
	}

	bool isBoolean() const override
	{
		return false;
	}

	bool isString() const override
	{
		return false;
	}

	bool isDate() const override
	{
		return true;
	}

	bool isTime() const override
	{
		return true;
	}

	bool isDateTime() const override
	{
		return true;
	}

	bool isUUID() const override
	{
		return false;
	}

private:
	[[nodiscard]] Timestamp utcTimestamp() const
		/// Returns the UTC time of the value; LocalDateTime::timestamp() returns its local time.
	{
		return Timestamp::fromUtcTime(_val.utcTime());
	}

	LocalDateTime _val;
};


template <>
class VarHolderImpl<Timestamp>: public VarHolder
{
public:
	VarHolderImpl(const Timestamp& val): _val(val)
	{
	}

	~VarHolderImpl() override = default;

	using DestroysOnlyValue = VarHolderImpl; /// The destructor destroys only the value.

	VarHolderImpl() = delete;
	VarHolderImpl(const VarHolderImpl&) = delete;
	VarHolderImpl& operator=(const VarHolderImpl&) = delete;

	const std::type_info& type() const override
	{
		return typeid(Timestamp);
	}

	void convert(Int64& val) const override
	{
		val = _val.epochMicroseconds();
	}

	void convert(UInt64& val) const override
	{
		val = Impl::convertNumber<UInt64>(_val.epochMicroseconds());
	}

#ifdef POCO_INT64_IS_LONG

	void convert(long long& val) const override
	{
		val = _val.epochMicroseconds();
	}

	void convert(unsigned long long& val) const override
	{
		val = Impl::convertNumber<unsigned long long>(_val.epochMicroseconds());
	}

#endif

	void convert(std::string& val) const override
	{
		val = Impl::formatTimeValue(_val);
	}

	void appendJSON(std::string& json) const override
	{
		appendStringAsJSON(json);
	}

	void convert(DateTime& val) const override
	{
		val = _val;
	}

	void convert(LocalDateTime &ldt) const override
	{
		ldt = _val;
	}

	void convert(Timestamp &ts) const override
	{
		ts = _val;
	}

	VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _val);
	}

	VarHolder* moveTo(Placeholder<VarHolder>* pVarHolder) noexcept override
	{
		return moveHolder(pVarHolder, _val);
	}

	const Timestamp& value() const
	{
		return _val;
	}

	bool isArray() const override
	{
		return false;
	}

	bool isStruct() const override
	{
		return false;
	}

	bool isInteger() const override
	{
		return false;
	}

	bool isSigned() const override
	{
		return false;
	}

	bool isNumeric() const override
	{
		return false;
	}

	bool isBoolean() const override
	{
		return false;
	}

	bool isString() const override
	{
		return false;
	}

	bool isDate() const override
	{
		return true;
	}

	bool isTime() const override
	{
		return true;
	}

	bool isDateTime() const override
	{
		return true;
	}

	bool isUUID() const override
	{
		return false;
	}

private:
	Timestamp _val;
};


template <>
class VarHolderImpl<UUID>: public VarHolder
{
public:
	VarHolderImpl(const UUID& val): _val(val)
	{
	}

	~VarHolderImpl() override = default;

	using DestroysOnlyValue = VarHolderImpl; /// The destructor destroys only the value.

	VarHolderImpl() = delete;
	VarHolderImpl(const VarHolderImpl&) = delete;
	VarHolderImpl& operator=(const VarHolderImpl&) = delete;

	const std::type_info& type() const override
	{
		return typeid(UUID);
	}

	void convert(std::string& val) const override
	{
		val = _val.toString();
	}

	void appendJSON(std::string& json) const override
	{
		appendStringAsJSON(json);
	}

	void convert(UUID& val) const override
	{
		val = _val;
	}

	VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _val);
	}

	VarHolder* moveTo(Placeholder<VarHolder>* pVarHolder) noexcept override
	{
		return moveHolder(pVarHolder, _val);
	}

	const UUID& value() const
	{
		return _val;
	}

	bool isArray() const override
	{
		return false;
	}

	bool isStruct() const override
	{
		return false;
	}

	bool isInteger() const override
	{
		return false;
	}

	bool isSigned() const override
	{
		return false;
	}

	bool isNumeric() const override
	{
		return false;
	}

	bool isBoolean() const override
	{
		return false;
	}

	bool isString() const override
	{
		return false;
	}

	bool isDate() const override
	{
		return false;
	}

	bool isTime() const override
	{
		return false;
	}

	bool isDateTime() const override
	{
		return false;
	}

	bool isUUID() const override
	{
		return true;
	}

private:
	Poco::UUID _val;
};


using Vector = std::vector<Var>;
using Deque = std::deque<Var>;
using List = std::list<Var>;
using Array = Vector;


} // namespace Poco::Dynamic


#endif // Foundation_VarHolder_INCLUDED
