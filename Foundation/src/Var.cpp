//
// Var.cpp
//
// Library: Foundation
// Package: Core
// Module:  Var
//
// Copyright (c) 2007, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//


#include "Poco/Dynamic/Var.h"
#include "Poco/Dynamic/Struct.h"
#include "Poco/Dynamic/VarHolder.h"
#include "Poco/Ascii.h"
#include "Poco/Bugcheck.h"
#include "Poco/Exception.h"
#include "Poco/Format.h"
#include "Poco/NumberParser.h"
#include "Poco/NumericString.h"
#include "Poco/Placeholder.h"
#include "Poco/Timestamp.h"
#include "Poco/Types.h"
#include "Poco/UnicodeConverter.h"
#include "Poco/UTFString.h"
#include "Poco/ValueTypeId.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include <utility>


namespace Poco::Dynamic {


namespace {


enum class Kind
	/// The kinds of values, in the order in which operator <=> sorts them.
{
	EMPTY,
	BOOLEAN,
	NUMBER,
	STRING,
	TIME,
	OTHER
};


using Number = std::variant<Int64, UInt64, double, long double>;
	/// A number as the operators compute with it: a signed or an unsigned
	/// integer, double for float and double, or long double.


template <typename T>
constexpr unsigned char TYPE_ID_OF = Placeholder<VarHolder>::holderTypeId<VarHolderImpl<T>, T>();


template <typename T>
[[nodiscard]] const T& valueOf(const VarHolder* pHolder)
{
	return static_cast<const VarHolderImpl<T>*>(pHolder)->value();
}


[[nodiscard]] bool holdsString(unsigned char typeId)
	/// Returns true if typeId is the type id of std::string. Without type ids, it is always false.
{
	return typeId != Poco::Impl::TYPE_ID_OTHER && typeId == TYPE_ID_OF<std::string>;
}


template <typename T>
[[nodiscard]] Number toNumber(T value)
{
	if constexpr (std::is_same_v<T, long double>)
		return value;
	else if constexpr (std::is_floating_point_v<T>)
		return static_cast<double>(value);
	else if constexpr (Impl::isSignedType<T>())
		return static_cast<Int64>(value);
	else
		return Impl::convertNumber<UInt64>(value);
}


template <typename T, typename... Ts>
[[nodiscard]] std::optional<Number> numberWithTypeId(const VarHolder* pHolder, unsigned char typeId)
	/// Returns the number held if typeId is the type id of T or of one of Ts, otherwise no value.
{
	if (typeId == TYPE_ID_OF<T>) return toNumber(valueOf<T>(pHolder));
	if constexpr (sizeof...(Ts) > 0)
		return numberWithTypeId<Ts...>(pHolder, typeId);
	else
		return std::nullopt;
}


[[nodiscard]] std::optional<Number> numberOf(const VarHolder* pHolder, unsigned char typeId)
	/// Returns the number held, or no value if the holder is null or holds no number.
{
	if (pHolder == nullptr) return std::nullopt;

	if (typeId != Poco::Impl::TYPE_ID_OTHER)
	{
		const std::optional<Number> number = numberWithTypeId<int, long, long long, double, unsigned, unsigned long,
			unsigned long long, signed char, unsigned char, short, unsigned short, float, long double>(pHolder, typeId);
		// Every number type of Foundation is listed; a holder of another library may hold a number.
		if (number.has_value() || typeId <= Poco::Impl::JSON_TYPE_ID_BASE) return number;
	}

	if (!pHolder->isNumeric()) return std::nullopt;

	if (pHolder->isInteger())
	{
		if (pHolder->isSigned())
		{
			Int64 value = 0;
			pHolder->convert(value);
			return value;
		}
		UInt64 value = 0;
		pHolder->convert(value);
		return value;
	}
	if (pHolder->type() == typeid(long double)) return valueOf<long double>(pHolder);

	double value = 0;
	pHolder->convert(value);
	return value;
}


[[nodiscard]] Kind kindOf(const VarHolder* pHolder)
{
	if (pHolder == nullptr) return Kind::EMPTY;
	if (pHolder->isBoolean()) return Kind::BOOLEAN;
	if (pHolder->isNumeric()) return Kind::NUMBER;
	// The operators treat a char as a one-character string.
	if (pHolder->isString() || pHolder->type() == typeid(char)) return Kind::STRING;
	if (pHolder->isDate() || pHolder->isTime()) return Kind::TIME;
	return Kind::OTHER;
}


[[nodiscard]] const char* symbolOf(Impl::Operation operation)
{
	switch (operation)
	{
	case Impl::Operation::ADD:
		return "+";
	case Impl::Operation::SUBTRACT:
		return "-";
	case Impl::Operation::MULTIPLY:
		return "*";
	case Impl::Operation::DIVIDE:
		return "/";
	case Impl::Operation::MODULO:
		return "%";
	default:
		poco_bugcheck();
	}
}


template <typename T>
[[nodiscard]] T calculateIntegers(T left, Impl::Operation operation, T right)
	/// Returns the result of the operation. Throws a RangeException if it does not fit
	/// into T, an InvalidArgumentException for a division or a modulo by zero.
{
	constexpr T MIN = std::numeric_limits<T>::min();
	constexpr T MAX = std::numeric_limits<T>::max();

	bool fits = true;
	T result = 0;
	switch (operation)
	{
	case Impl::Operation::ADD:
		if constexpr (std::is_signed_v<T>)
			fits = (right >= 0) ? left <= MAX - right : left >= MIN - right;
		else
			fits = left <= MAX - right;
		if (fits) result = left + right;
		break;
	case Impl::Operation::SUBTRACT:
		if constexpr (std::is_signed_v<T>)
			fits = (right >= 0) ? left >= MIN + right : left <= MAX + right;
		else
			fits = left >= right;
		if (fits) result = left - right;
		break;
	case Impl::Operation::MULTIPLY:
		fits = Poco::safeMultiply(result, left, right);
		break;
	case Impl::Operation::DIVIDE:
		if (right == 0) throw InvalidArgumentException("Integer division by zero");
		if constexpr (std::is_signed_v<T>)
			fits = left != MIN || right != -1;
		if (fits) result = left / right;
		break;
	case Impl::Operation::MODULO:
		if (right == 0) throw InvalidArgumentException("Integer modulo by zero");
		// MIN % -1 is 0, but computing it overflows.
		if constexpr (std::is_signed_v<T>)
		{
			if (right == -1) break;
		}
		result = left % right;
		break;
	default:
		poco_bugcheck();
	}
	if (!fits)
	{
		throw RangeException(Poco::format("%s %s %s does not fit into %s",
			std::to_string(left), std::string(symbolOf(operation)), std::to_string(right), Poco::demangle<T>()));
	}
	return result;
}


template <typename T>
[[nodiscard]] T calculateFloatingPoint(T left, Impl::Operation operation, T right)
{
	switch (operation)
	{
	case Impl::Operation::ADD:
		return left + right;
	case Impl::Operation::SUBTRACT:
		return left - right;
	case Impl::Operation::MULTIPLY:
		return left * right;
	case Impl::Operation::DIVIDE:
		return left / right;
	case Impl::Operation::MODULO:
		return std::fmod(left, right);
	default:
		poco_bugcheck();
	}
}


template <typename T>
[[nodiscard]] T numberAs(const Number& number)
	/// Returns the number as T: an integer converts to a floating-point type with rounding,
	/// an unsigned integer to Int64 only if it fits.
{
	return std::visit([](auto value) -> T
		{
			if constexpr (std::is_floating_point_v<T>)
				return static_cast<T>(value);
			else
				return Impl::convertNumber<T>(value);
		}, number);
}


[[nodiscard]] Var calculateNumbers(const Number& left, Impl::Operation operation, const Number& right)
{
	if (std::holds_alternative<Int64>(left) && std::holds_alternative<Int64>(right))
		return calculateIntegers(std::get<Int64>(left), operation, std::get<Int64>(right));
	if (std::holds_alternative<long double>(left) || std::holds_alternative<long double>(right))
		return calculateFloatingPoint(numberAs<long double>(left), operation, numberAs<long double>(right));
	if (std::holds_alternative<double>(left) || std::holds_alternative<double>(right))
		return calculateFloatingPoint(numberAs<double>(left), operation, numberAs<double>(right));
	if (std::holds_alternative<UInt64>(left) && std::holds_alternative<UInt64>(right))
		return calculateIntegers(std::get<UInt64>(left), operation, std::get<UInt64>(right));
	return calculateIntegers(numberAs<Int64>(left), operation, numberAs<Int64>(right));
}


template <typename R, typename T, typename... Ts>
[[nodiscard]] R numberWithTypeIdAs(const VarHolder* pHolder, unsigned char typeId)
	/// Returns the number held as R, as numberAs() does; typeId is the type id of T or of one of Ts.
{
	if constexpr (sizeof...(Ts) > 0)
	{
		if (typeId != TYPE_ID_OF<T>) return numberWithTypeIdAs<R, Ts...>(pHolder, typeId);
	}
	if constexpr (std::is_floating_point_v<R>)
		return numberAs<R>(toNumber(valueOf<T>(pHolder)));
	else
		return Impl::convertNumber<R>(valueOf<T>(pHolder));
}


enum class Category: unsigned char
	/// The category of a number whose type has a type id, except long double.
{
	NONE,
	SIGNED,
	UNSIGNED,
	FLOATING_POINT
};


constexpr std::size_t TYPE_ID_COUNT = 256;
static_assert(std::numeric_limits<unsigned char>::max() < TYPE_ID_COUNT, "the categories must have an entry for every type id");


using Categories = std::array<Category, TYPE_ID_COUNT>;
	/// The category of each type id.


template <typename... Ts>
struct NumberTypes
	/// Number types with a type id, whose values calculate() reads without building a Number.
{
	static constexpr void assign(Categories& categories, Category category)
		/// Assigns category to the type ids of Ts.
	{
		((categories[TYPE_ID_OF<Ts>] = category), ...);
	}

	template <typename R>
	[[nodiscard]] static R valueAs(const VarHolder* pHolder, unsigned char typeId)
		/// Returns the number held as R; typeId is the type id of one of Ts.
	{
		return numberWithTypeIdAs<R, Ts...>(pHolder, typeId);
	}
};


using SignedIntegers = NumberTypes<int, long, long long, short, signed char>;
using UnsignedIntegers = NumberTypes<unsigned, unsigned long, unsigned long long, unsigned short, unsigned char>;
using FloatingPoints = NumberTypes<double, float>;
using CategorizedNumbers = NumberTypes<int, long, long long, double, unsigned, unsigned long,
	unsigned long long, signed char, unsigned char, short, unsigned short, float>;
	/// The types of SignedIntegers, UnsignedIntegers and FloatingPoints.


constexpr Categories CATEGORIES = []
	{
		Categories categories{};
		SignedIntegers::assign(categories, Category::SIGNED);
		UnsignedIntegers::assign(categories, Category::UNSIGNED);
		FloatingPoints::assign(categories, Category::FLOATING_POINT);
		// Without small object optimization, every type id is TYPE_ID_OTHER.
		categories[Poco::Impl::TYPE_ID_OTHER] = Category::NONE;
		return categories;
	}();
	/// A table, so that the category of an operand is one load.


template <typename I, typename F>
[[nodiscard]] std::partial_ordering compareIntegerWithFloatingPoint(I integer, F floatingPoint)
	/// Compares exactly, without rounding the integer to F.
{
	// A NaN follows every other number (see Impl::compareFloatingPoint()).
	if (std::isnan(floatingPoint)) return std::partial_ordering::less;

	// lowest() and max() + 1 = 2^digits are exact in F.
	constexpr F LOWER = static_cast<F>(std::numeric_limits<I>::lowest());
	constexpr F UPPER = static_cast<F>(std::uintmax_t{1} << (std::numeric_limits<I>::digits - 1)) * 2;
	if (floatingPoint >= UPPER) return std::partial_ordering::less;
	if (floatingPoint < LOWER) return std::partial_ordering::greater;

	const F truncated = std::trunc(floatingPoint);
	const auto order = integer <=> static_cast<I>(truncated);
	if (std::is_neq(order)) return order;
	return truncated <=> floatingPoint;
}


template <typename F, typename I>
[[nodiscard]] std::partial_ordering compareFloatingPointWithInteger(F floatingPoint, I integer)
{
	const std::partial_ordering order = compareIntegerWithFloatingPoint(integer, floatingPoint);
	if (std::is_lt(order)) return std::partial_ordering::greater;
	if (std::is_gt(order)) return std::partial_ordering::less;
	return order;
}


[[nodiscard]] std::partial_ordering compareNumbers(const Number& left, const Number& right)
{
	return std::visit([](auto a, auto b) -> std::partial_ordering
		{
			using A = decltype(a);
			using B = decltype(b);
			if constexpr (std::is_integral_v<A> && std::is_integral_v<B>)
			{
				if (std::cmp_less(a, b)) return std::partial_ordering::less;
				if (std::cmp_greater(a, b)) return std::partial_ordering::greater;
				return std::partial_ordering::equivalent;
			}
			else if constexpr (std::is_integral_v<A>)
				return compareIntegerWithFloatingPoint(a, b);
			else if constexpr (std::is_integral_v<B>)
				return compareFloatingPointWithInteger(a, b);
			else
				return Impl::compareFloatingPoint(a, b);
		}, left, right);
}


[[nodiscard]] std::string stringOf(const VarHolder* pHolder)
{
	std::string result;
	pHolder->convert(result);
	return result;
}


[[nodiscard]] std::partial_ordering compareOther(const VarHolder* pLeft, const VarHolder* pRight)
	/// Compares values of different types by their type, values of the same type by their string conversion.
{
	if (pLeft->type() != pRight->type())
		return pLeft->type().before(pRight->type()) ? std::partial_ordering::less : std::partial_ordering::greater;
	return stringOf(pLeft) <=> stringOf(pRight);
}


[[nodiscard]] Timestamp::TimeVal utcMicrosecondsOf(const VarHolder* pHolder)
	/// Returns the UTC time of a date and time value in microseconds since the epoch.
{
	Timestamp value(0);
	pHolder->convert(value);
	return value.epochMicroseconds();
}


[[nodiscard]] std::partial_ordering compareTimes(const VarHolder* pLeft, const VarHolder* pRight)
{
	const bool leftIsDateTime = pLeft->isDateTime();
	const bool rightIsDateTime = pRight->isDateTime();
	if (leftIsDateTime && rightIsDateTime)
		return utcMicrosecondsOf(pLeft) <=> utcMicrosecondsOf(pRight);
	if (leftIsDateTime != rightIsDateTime)
		return leftIsDateTime ? std::partial_ordering::less : std::partial_ordering::greater;
	return compareOther(pLeft, pRight);
}


[[nodiscard]] Var unitOf(const Var& value)
	/// Returns 1 of the signedness of the integer value, which the increment
	/// and decrement operators add and subtract.
{
	if (value.isEmpty())
		throw InvalidAccessException("Can not calculate with an empty value.");
	if (!value.isInteger())
		throw InvalidArgumentException(Poco::format("Increment and decrement are not defined for %s", value.typeName()));
	return value.isSigned() ? Var(Int64(1)) : Var(UInt64(1));
}


class JSONParser
	/// The parser of Var::parse(): a recursive-descent parser of
	/// JSON texts (RFC 8259) that builds the value while it reads.
{
public:
	JSONParser() = delete;
	explicit JSONParser(std::string_view json);
	JSONParser(const JSONParser&) = delete;
	JSONParser(JSONParser&&) = delete;
	~JSONParser() = default;

	JSONParser& operator = (const JSONParser&) = delete;
	JSONParser& operator = (JSONParser&&) = delete;

	[[nodiscard]] Var parse();
		/// Returns the value of the whole text.

private:
	static constexpr std::size_t MAX_DEPTH = 128;
		/// The deepest nesting of objects and arrays, which bounds the recursion.
	static constexpr unsigned char FIRST_UNESCAPED = 0x20;
		/// Characters below it must be escaped in a string.
	static constexpr std::size_t HEX_DIGITS = 4;
		/// The number of hexadecimal digits of a \u escape sequence.
	static constexpr UTF16Char FIRST_HIGH_SURROGATE = 0xD800;
	static constexpr UTF16Char FIRST_LOW_SURROGATE = 0xDC00;
	static constexpr UTF16Char END_OF_LOW_SURROGATES = 0xE000;

	[[nodiscard]] Var parseValue(std::size_t depth);
	[[nodiscard]] Var parseObject(std::size_t depth);
	[[nodiscard]] Var parseArray(std::size_t depth);
	[[nodiscard]] std::string parseString();
	void parseEscape(std::string& result);
	void parseUnicodeEscape(std::string& result);
	[[nodiscard]] UTF16Char parseCodeUnit();
	[[nodiscard]] Var parseNumber();
	void parseLiteral(std::string_view literal);
	void skipWhiteSpace();
	[[nodiscard]] bool skipDigits();
	bool consume(char ch);
	void expect(char ch, const char* what);
	[[noreturn]] void fail(const char* what) const;
	[[noreturn]] void failOutOfRange(std::size_t start, const char* range) const;

	std::string_view _json;
	std::size_t _pos = 0;
};


JSONParser::JSONParser(std::string_view json):
	_json(json)
{
}


Var JSONParser::parse()
{
	Var value = parseValue(0);
	skipWhiteSpace();
	if (_pos != _json.size()) fail("text follows the value");
	return value;
}


Var JSONParser::parseValue(std::size_t depth)
{
	skipWhiteSpace();
	if (_pos == _json.size()) fail("a value is missing");
	switch (_json[_pos])
	{
	case '{':
		return parseObject(depth + 1);
	case '[':
		return parseArray(depth + 1);
	case '"':
		return parseString();
	case 't':
		parseLiteral("true");
		return true;
	case 'f':
		parseLiteral("false");
		return false;
	case 'n':
		parseLiteral("null");
		return Var();
	default:
		return parseNumber();
	}
}


Var JSONParser::parseObject(std::size_t depth)
{
	if (depth > MAX_DEPTH) fail("objects and arrays are nested too deeply");
	++_pos;
	DynamicStruct object;
	skipWhiteSpace();
	if (consume('}')) return object;
	do
	{
		skipWhiteSpace();
		if (_pos == _json.size() || _json[_pos] != '"') fail("a member name is missing");
		std::string name = parseString();
		skipWhiteSpace();
		expect(':', "':' is missing after a member name");
		object.insert(std::move(name), parseValue(depth));
		skipWhiteSpace();
	}
	while (consume(','));
	expect('}', "',' or '}' is missing");
	return object;
}


Var JSONParser::parseArray(std::size_t depth)
{
	if (depth > MAX_DEPTH) fail("objects and arrays are nested too deeply");
	++_pos;
	std::vector<Var> array;
	skipWhiteSpace();
	if (consume(']')) return array;
	do
	{
		array.push_back(parseValue(depth));
		skipWhiteSpace();
	}
	while (consume(','));
	expect(']', "',' or ']' is missing");
	return array;
}


std::string JSONParser::parseString()
{
	++_pos;
	std::string result;
	while (true)
	{
		const std::size_t start = _pos;
		while (_pos < _json.size() && _json[_pos] != '"' && _json[_pos] != '\\' &&
			static_cast<unsigned char>(_json[_pos]) >= FIRST_UNESCAPED)
		{
			++_pos;
		}
		result.append(_json.substr(start, _pos - start));
		if (_pos == _json.size()) fail("a string is not terminated");
		const char ch = _json[_pos++];
		if (ch == '"') return result;
		if (ch != '\\') fail("a control character in a string is not escaped");
		parseEscape(result);
	}
}


void JSONParser::parseEscape(std::string& result)
{
	if (_pos == _json.size()) fail("a string is not terminated");
	switch (_json[_pos++])
	{
	case '"':
		result += '"';
		break;
	case '\\':
		result += '\\';
		break;
	case '/':
		result += '/';
		break;
	case 'b':
		result += '\b';
		break;
	case 'f':
		result += '\f';
		break;
	case 'n':
		result += '\n';
		break;
	case 'r':
		result += '\r';
		break;
	case 't':
		result += '\t';
		break;
	case 'u':
		parseUnicodeEscape(result);
		break;
	default:
		fail("an escape sequence is not valid");
	}
}


void JSONParser::parseUnicodeEscape(std::string& result)
{
	std::array<UTF16Char, 2> units{parseCodeUnit(), 0};
	std::size_t count = 1;
	if (units[0] >= FIRST_HIGH_SURROGATE && units[0] < FIRST_LOW_SURROGATE)
	{
		if (!_json.substr(_pos).starts_with("\\u")) fail("a high surrogate is not followed by a low surrogate");
		_pos += 2;
		units[1] = parseCodeUnit();
		if (units[1] < FIRST_LOW_SURROGATE || units[1] >= END_OF_LOW_SURROGATES) fail("a high surrogate is not followed by a low surrogate");
		count = 2;
	}
	else if (units[0] >= FIRST_LOW_SURROGATE && units[0] < END_OF_LOW_SURROGATES)
	{
		fail("a low surrogate does not follow a high surrogate");
	}
	std::string utf8;
	UnicodeConverter::convert(units.data(), count, utf8);
	result.append(utf8);
}


UTF16Char JSONParser::parseCodeUnit()
{
	const std::string_view digits = _json.substr(_pos, HEX_DIGITS);
	unsigned value = 0;
	if (digits.size() != HEX_DIGITS || !std::ranges::all_of(digits, &Ascii::isHexDigit) ||
		!Poco::strToInt(digits.data(), digits.data() + digits.size(), value, NumberParser::NUM_BASE_HEX, 0))
	{
		fail("a \\u escape sequence needs four hexadecimal digits");
	}
	_pos += HEX_DIGITS;
	return static_cast<UTF16Char>(value);
}


Var JSONParser::parseNumber()
{
	const std::size_t start = _pos;
	consume('-');
	if (!consume('0') && !skipDigits()) fail("a value is not valid");
	bool isInteger = true;
	if (consume('.'))
	{
		isInteger = false;
		if (!skipDigits()) fail("a digit is missing after the decimal point");
	}
	if (consume('e') || consume('E'))
	{
		isInteger = false;
		if (!consume('+')) consume('-');
		if (!skipDigits()) fail("a digit is missing in the exponent");
	}
	const std::string_view number = _json.substr(start, _pos - start);
	// The syntax is checked, so a number that does not convert is out of range.
	if (isInteger)
	{
		const char* pBegin = number.data();
		const char* pEnd = number.data() + number.size();
		Int64 signedValue = 0;
		if (Poco::strToInt(pBegin, pEnd, signedValue, NumberParser::NUM_BASE_DEC, 0)) return signedValue;
		UInt64 unsignedValue = 0;
		if (Poco::strToInt(pBegin, pEnd, unsignedValue, NumberParser::NUM_BASE_DEC, 0)) return unsignedValue;
		failOutOfRange(start, "Int64 and UInt64");
	}
	double value = 0;
	if (!NumberParser::tryParseFloat(std::string(number), value)) failOutOfRange(start, "double");
	return value;
}


void JSONParser::parseLiteral(std::string_view literal)
{
	if (!_json.substr(_pos).starts_with(literal)) fail("a value is not valid");
	_pos += literal.size();
}


void JSONParser::skipWhiteSpace()
{
	while (_pos < _json.size() &&
		(_json[_pos] == ' ' || _json[_pos] == '\t' || _json[_pos] == '\n' || _json[_pos] == '\r'))
	{
		++_pos;
	}
}


bool JSONParser::skipDigits()
{
	const std::size_t start = _pos;
	while (_pos < _json.size() && Ascii::isDigit(_json[_pos])) ++_pos;
	return _pos != start;
}


bool JSONParser::consume(char ch)
{
	if (_pos == _json.size() || _json[_pos] != ch) return false;
	++_pos;
	return true;
}


void JSONParser::expect(char ch, const char* what)
{
	if (!consume(ch)) fail(what);
}


void JSONParser::fail(const char* what) const
{
	throw SyntaxException(Poco::format("Not a JSON text: %s at position %z", std::string(what), _pos));
}


void JSONParser::failOutOfRange(std::size_t start, const char* range) const
{
	throw RangeException(Poco::format("JSON number %s at position %z is outside the range of %s",
		std::string(_json.substr(start, _pos - start)), start, std::string(range)));
}


} // namespace


Var::Var(const char* pVal)
{
	if (pVal == nullptr) throw InvalidArgumentException("Can not create a Var from a null pointer.");
	moveIn(std::string(pVal));
}


Var::Var(std::string_view val)
{
	moveIn(std::string(val));
}


Var::Var(const Var& other)
{
	if ((this != &other) && !other.isEmpty())
			construct(other);
}


Var::Var(Var&& other) noexcept
{
	_placeholder.moveFrom(other._placeholder);
}


Var& Var::operator = (const Var& rhs)
{
	if (this == &rhs) return *this;
	if (_placeholder.canTakeCloneOf(rhs._placeholder))
	{
		// rhs cannot live inside a leaf, and its clone cannot throw
		clear();
		construct(rhs);
	}
	else if (!_placeholder.holdsSameTypeAs(rhs._placeholder) || !content()->assignFrom(*rhs.content()))
	{
		Var tmp(rhs);
		_placeholder.moveFrom(tmp._placeholder);
	}
	return *this;
}


Var& Var::operator = (Var&& other) noexcept
{
	if (this == &other) return *this;
	if (_placeholder.holdsLeaf())
	{
		// other cannot live inside a leaf
		_placeholder.moveFrom(other._placeholder);
	}
	else
	{
		Var tmp(std::move(other));
		_placeholder.moveFrom(tmp._placeholder);
	}
	return *this;
}


Var Var::calculate(const Var& left, Impl::Operation operation, const Var& right)
{
	const VarHolder* pLeft = left.content();
	const VarHolder* pRight = right.content();
	const unsigned char leftTypeId = left._placeholder.typeId();
	const unsigned char rightTypeId = right._placeholder.typeId();
	if (operation == Impl::Operation::ADD && holdsString(leftTypeId) && holdsString(rightTypeId))
	{
		const std::string& leftString = valueOf<std::string>(pLeft);
		const std::string& rightString = valueOf<std::string>(pRight);
		std::string result;
		result.reserve(leftString.size() + rightString.size());
		result.append(leftString).append(rightString);
		return result;
	}

	// Numbers with a type id, except long double and mixed signedness, follow the rule of
	// calculateNumbers() without building a Number.
	const Category leftCategory = CATEGORIES[leftTypeId];
	const Category rightCategory = CATEGORIES[rightTypeId];
	if (leftCategory == Category::SIGNED && rightCategory == Category::SIGNED)
	{
		return calculateIntegers(SignedIntegers::valueAs<Int64>(pLeft, leftTypeId), operation,
			SignedIntegers::valueAs<Int64>(pRight, rightTypeId));
	}
	if (leftCategory == Category::UNSIGNED && rightCategory == Category::UNSIGNED)
	{
		return calculateIntegers(UnsignedIntegers::valueAs<UInt64>(pLeft, leftTypeId), operation,
			UnsignedIntegers::valueAs<UInt64>(pRight, rightTypeId));
	}
	if (leftCategory != Category::NONE && rightCategory != Category::NONE &&
		(leftCategory == Category::FLOATING_POINT || rightCategory == Category::FLOATING_POINT))
	{
		return calculateFloatingPoint(CategorizedNumbers::valueAs<double>(pLeft, leftTypeId), operation,
			CategorizedNumbers::valueAs<double>(pRight, rightTypeId));
	}

	const std::optional<Number> leftNumber = numberOf(pLeft, leftTypeId);
	const std::optional<Number> rightNumber = numberOf(pRight, rightTypeId);
	if (leftNumber.has_value() && rightNumber.has_value())
		return calculateNumbers(*leftNumber, operation, *rightNumber);

	if (pLeft == nullptr || pRight == nullptr)
		throw InvalidAccessException("Can not calculate with an empty value.");
	if (operation == Impl::Operation::ADD && kindOf(pLeft) == Kind::STRING && kindOf(pRight) == Kind::STRING)
		return left.convert<std::string>() + right.convert<std::string>();

	throw InvalidArgumentException(Poco::format("Operator %s is not defined for %s and %s",
		std::string(symbolOf(operation)), left.typeName(), right.typeName()));
}


Var& Var::assignResult(Impl::Operation operation, const Var& other)
{
	Var result = calculate(*this, operation, other);
	// A string, or a number whose holder cannot take the result, takes the type of the result.
	if (content()->assignNumber(*result.content())) return *this;
	return *this = std::move(result);
}


Var& Var::operator ++ ()
{
	return *this += unitOf(*this);
}


Var Var::operator ++ (int)
{
	Var previous(*this);
	++*this;
	return previous;
}


Var& Var::operator -- ()
{
	return *this -= unitOf(*this);
}


Var Var::operator -- (int)
{
	Var previous(*this);
	--*this;
	return previous;
}


std::partial_ordering Var::operator <=> (const Var& other) const
{
	const VarHolder* pLeft = content();
	const VarHolder* pRight = other.content();
	const unsigned char leftTypeId = _placeholder.typeId();
	const unsigned char rightTypeId = other._placeholder.typeId();
	if (holdsString(leftTypeId) && holdsString(rightTypeId))
		return valueOf<std::string>(pLeft) <=> valueOf<std::string>(pRight);

	const std::optional<Number> leftNumber = numberOf(pLeft, leftTypeId);
	const std::optional<Number> rightNumber = numberOf(pRight, rightTypeId);
	if (leftNumber.has_value() && rightNumber.has_value())
		return compareNumbers(*leftNumber, *rightNumber);

	const Kind leftKind = leftNumber.has_value() ? Kind::NUMBER : kindOf(pLeft);
	const Kind rightKind = rightNumber.has_value() ? Kind::NUMBER : kindOf(pRight);
	if (leftKind != rightKind) return leftKind <=> rightKind;

	switch (leftKind)
	{
	case Kind::EMPTY:
		return std::partial_ordering::equivalent;
	case Kind::BOOLEAN:
		return convert<bool>() <=> other.convert<bool>();
	case Kind::STRING:
		return stringOf(pLeft) <=> stringOf(pRight);
	case Kind::TIME:
		return compareTimes(pLeft, pRight);
	default:
		return compareOther(pLeft, pRight);
	}
}


std::string Var::typeName(bool demangle) const
{
	VarHolder* pHolder = content();
	return (pHolder != nullptr) ? demangle ? Poco::demangle(pHolder->type().name()) : pHolder->type().name() : std::string();
}


template <typename T, typename E>
VarHolderImpl<T>* Var::holderImpl(const std::string errorMessage) const
{
	VarHolderImpl<T>* pHolderImpl = holderOf<T>();
	if (pHolderImpl != nullptr)
		return pHolderImpl;

	if (content() == nullptr)
		throwEmptyAccess();
	else
		throw E(errorMessage);
}


void Var::throwEmptyConversion()
{
	throw InvalidAccessException("Can not convert empty value.");
}


void Var::throwEmptyAccess()
{
	throw InvalidAccessException("Can not access empty value.");
}


void Var::throwExtractError(const VarHolder* pHolder, const std::type_info& to)
{
	if (pHolder == nullptr)
		throw InvalidAccessException("Can not extract empty value.");
	else
		throw BadCastException("Can not convert " + Poco::demangle(pHolder->type().name()) + " to " + Poco::demangle(to.name()) + ".");
}


char& Var::at(std::size_t n)
{
	if (isString())
	{
		return holderImpl<std::string,
			InvalidAccessException>("Not a string.")->operator[](n);
	}

	throw InvalidAccessException("Not a string.");
}


std::string Var::toString() const
{
	VarHolder* pHolder = content();

	if (!pHolder)
		throw InvalidAccessException("Can not convert empty value.");

	if (const VarHolderImpl<std::string>* pString = holderOf<std::string>(); pString != nullptr)
		return pString->value();
	else
	{
		std::string result;
		pHolder->convert(result);
		return result;
	}
}


Var Var::parse(std::string_view json)
{
	JSONParser parser(json);
	return parser.parse();
}


std::string Var::toString(const Var& any)
{
	std::string json;
	any.appendJSON(json);
	return json;
}


} // namespace Poco::Dynamic

