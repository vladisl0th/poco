//
// Any.cpp
//
// Library: Foundation
// Package: Core
// Module:  Any
//
// Copyright (c) 2026, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//


#include "Poco/Any.h"
#include "Poco/DateTime.h"
#include "Poco/Exception.h"
#include "Poco/LocalDateTime.h"
#include "Poco/Timestamp.h"
#include "Poco/Types.h"
#include "Poco/UUID.h"
#include <string>
#include <typeinfo>


namespace Poco {


#if defined(POCO_OS_FAMILY_WINDOWS) && defined(Foundation_EXPORTS)

template class Foundation_API Any::Holder<bool>;
template class Foundation_API Any::Holder<char>;
template class Foundation_API Any::Holder<signed char>;
template class Foundation_API Any::Holder<unsigned char>;
template class Foundation_API Any::Holder<wchar_t>;
template class Foundation_API Any::Holder<char8_t>;
template class Foundation_API Any::Holder<char16_t>;
template class Foundation_API Any::Holder<char32_t>;
template class Foundation_API Any::Holder<short>;
template class Foundation_API Any::Holder<unsigned short>;
template class Foundation_API Any::Holder<int>;
template class Foundation_API Any::Holder<unsigned>;
template class Foundation_API Any::Holder<long>;
template class Foundation_API Any::Holder<unsigned long>;
template class Foundation_API Any::Holder<long long>;
template class Foundation_API Any::Holder<unsigned long long>;
template class Foundation_API Any::Holder<float>;
template class Foundation_API Any::Holder<double>;
template class Foundation_API Any::Holder<long double>;
template class Foundation_API Any::Holder<std::string>;
template class Foundation_API Any::Holder<std::wstring>;
template class Foundation_API Any::Holder<std::u8string>;
template class Foundation_API Any::Holder<std::u16string>;
template class Foundation_API Any::Holder<std::u32string>;
template class Foundation_API Any::Holder<DateTime>;
template class Foundation_API Any::Holder<LocalDateTime>;
template class Foundation_API Any::Holder<Timestamp>;
template class Foundation_API Any::Holder<UUID>;

#else

template class Any::Holder<bool>;
template class Any::Holder<char>;
template class Any::Holder<signed char>;
template class Any::Holder<unsigned char>;
template class Any::Holder<wchar_t>;
template class Any::Holder<char8_t>;
template class Any::Holder<char16_t>;
template class Any::Holder<char32_t>;
template class Any::Holder<short>;
template class Any::Holder<unsigned short>;
template class Any::Holder<int>;
template class Any::Holder<unsigned>;
template class Any::Holder<long>;
template class Any::Holder<unsigned long>;
template class Any::Holder<long long>;
template class Any::Holder<unsigned long long>;
template class Any::Holder<float>;
template class Any::Holder<double>;
template class Any::Holder<long double>;
template class Any::Holder<std::string>;
template class Any::Holder<std::wstring>;
template class Any::Holder<std::u8string>;
template class Any::Holder<std::u16string>;
template class Any::Holder<std::u32string>;
template class Any::Holder<DateTime>;
template class Any::Holder<LocalDateTime>;
template class Any::Holder<Timestamp>;
template class Any::Holder<UUID>;

#endif


namespace Impl {


void throwAnyCastError(const char* function, const std::type_info* pHeld, const std::type_info& requested)
{
	std::string message = std::string(function) + ": Failed to convert between Any types ";
	if (pHeld != nullptr)
		message += "(" + Poco::demangle(pHeld->name()) + " => " + Poco::demangle(requested.name()) + ")";
	throw BadCastException(message);
}


} // namespace Impl


} // namespace Poco
