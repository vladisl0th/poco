//
// VarIterator.cpp
//
// Library: Foundation
// Package: Dynamic
// Module:  VarIterator
//
// Copyright (c) 2006, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//


#include "Poco/Dynamic/VarIterator.h"
#include "Poco/Dynamic/Var.h"
#include "Poco/Exception.h"
#include <cstddef>


namespace Poco::Dynamic::Impl {


namespace {


template <typename V, typename H>
V& elementAt(V& var, H& varHolder, const ElementCursor& cursor, std::size_t position)
{
	auto* pElement = varHolder.element(cursor, position);
	if (pElement != nullptr) return *pElement;

	if (position == 0 && !var.isString()) return var;

	throw RangeException("Index out of bounds.");
}


} // namespace


VarPosition::VarPosition(const Var* pVar, bool positionEnd):
	_pVar(pVar)
{
	if (_pVar == nullptr || _pVar->isEmpty()) throw InvalidAccessException("Cannot create iterator on empty Var");

	if (positionEnd || _pVar->size() == 0) _position = POSITION_END;
}


const Var& VarPosition::element() const
{
	if (_position == POSITION_END) throw InvalidAccessException("End of iterator reached.");

	const VarHolder& varHolder = holder();
	return elementAt(*_pVar, varHolder, _cursor, _position);
}


Var& VarPosition::mutableElement() const
{
	if (_position == POSITION_END) throw InvalidAccessException("End of iterator reached.");

	VarHolder& varHolder = holder();
	// Only a VarIterator calls this, and it is created from a non-const Var.
	return elementAt(const_cast<Var&>(*_pVar), varHolder, _cursor, _position);
}


void VarPosition::advance(std::ptrdiff_t n)
{
	const VarHolder& varHolder = holder();
	const auto size = static_cast<std::ptrdiff_t>(varHolder.size());
	const std::ptrdiff_t current = (_position == POSITION_END) ? size : static_cast<std::ptrdiff_t>(_position);
	if (n > size - current) throw RangeException("End of iterator reached.");
	if (n < -current) throw RangeException("Beginning of iterator reached.");

	const std::ptrdiff_t target = current + n;
	if (_cursor.state != ElementCursor::State::POSITION) varHolder.moveCursor(_cursor, static_cast<std::size_t>(target));
	_position = (target == size) ? POSITION_END : static_cast<std::size_t>(target);
}


std::ptrdiff_t VarPosition::distance(const VarPosition& other) const
{
	if (_position == other._position) return 0;

	const std::size_t size = (_position == POSITION_END || other._position == POSITION_END) ? holder().size() : 0;
	const std::size_t position = (_position == POSITION_END) ? size : _position;
	const std::size_t otherPosition = (other._position == POSITION_END) ? size : other._position;
	return static_cast<std::ptrdiff_t>(position) - static_cast<std::ptrdiff_t>(otherPosition);
}


VarHolder& VarPosition::holder() const
{
	VarHolder* pHolder = (_pVar != nullptr) ? _pVar->content() : nullptr;
	if (pHolder == nullptr) throw InvalidAccessException("Can not access empty value.");
	return *pHolder;
}


} // namespace Poco::Dynamic::Impl
