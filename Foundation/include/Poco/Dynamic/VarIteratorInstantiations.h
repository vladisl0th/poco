//
// VarIteratorInstantiations.h
//
// Library: Foundation
// Package: Dynamic
// Module:  VarIteratorInstantiations
//
// Declares the explicit instantiations of VarIterator and ConstVarIterator in Foundation,
// so that every user of VarIterator.h uses them instead of instantiating its own copy.
//
// Copyright (c) 2026, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//


#ifndef Foundation_VarIteratorInstantiations_INCLUDED
#define Foundation_VarIteratorInstantiations_INCLUDED


#include "Poco/Dynamic/VarIterator.h"


namespace Poco::Dynamic {


// With MinGW, a DLL does not export the inline members of an explicit instantiation,
// so code that uses the template instantiates it itself.
#if !defined(POCO_COMPILER_MINGW)
#if defined(POCO_OS_FAMILY_WINDOWS) && defined(Foundation_EXPORTS)

extern template class BasicVarIterator<Var>;
extern template class BasicVarIterator<const Var>;

#else

extern template class Foundation_API BasicVarIterator<Var>;
extern template class Foundation_API BasicVarIterator<const Var>;

#endif
#endif


} // namespace Poco::Dynamic


#endif // Foundation_VarIteratorInstantiations_INCLUDED
