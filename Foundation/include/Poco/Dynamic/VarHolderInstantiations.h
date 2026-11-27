//
// VarHolderInstantiations.h
//
// Library: Foundation
// Package: Dynamic
// Module:  VarHolderInstantiations
//
// Declares the explicit instantiations of the number holders in Foundation, so that
// every user of VarHolder.h uses them instead of instantiating its own copy.
//
// Copyright (c) 2026, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//


#ifndef Foundation_VarHolderInstantiations_INCLUDED
#define Foundation_VarHolderInstantiations_INCLUDED


#include "Poco/Dynamic/VarHolder.h"


namespace Poco::Dynamic {


// With MinGW, a DLL does not export the inline members of an explicit instantiation,
// so code that uses the template instantiates it itself.
#if !defined(POCO_COMPILER_MINGW)
#if defined(POCO_OS_FAMILY_WINDOWS) && defined(Foundation_EXPORTS)

extern template class VarHolderImpl<signed char>;
extern template class VarHolderImpl<unsigned char>;
extern template class VarHolderImpl<short>;
extern template class VarHolderImpl<unsigned short>;
extern template class VarHolderImpl<int>;
extern template class VarHolderImpl<unsigned>;
extern template class VarHolderImpl<long>;
extern template class VarHolderImpl<unsigned long>;
extern template class VarHolderImpl<long long>;
extern template class VarHolderImpl<unsigned long long>;
extern template class VarHolderImpl<float>;
extern template class VarHolderImpl<double>;
extern template class VarHolderImpl<long double>;

#else

extern template class Foundation_API VarHolderImpl<signed char>;
extern template class Foundation_API VarHolderImpl<unsigned char>;
extern template class Foundation_API VarHolderImpl<short>;
extern template class Foundation_API VarHolderImpl<unsigned short>;
extern template class Foundation_API VarHolderImpl<int>;
extern template class Foundation_API VarHolderImpl<unsigned>;
extern template class Foundation_API VarHolderImpl<long>;
extern template class Foundation_API VarHolderImpl<unsigned long>;
extern template class Foundation_API VarHolderImpl<long long>;
extern template class Foundation_API VarHolderImpl<unsigned long long>;
extern template class Foundation_API VarHolderImpl<float>;
extern template class Foundation_API VarHolderImpl<double>;
extern template class Foundation_API VarHolderImpl<long double>;

#endif
#endif


} // namespace Poco::Dynamic


#endif // Foundation_VarHolderInstantiations_INCLUDED
