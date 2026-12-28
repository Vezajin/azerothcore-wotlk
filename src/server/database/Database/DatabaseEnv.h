/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef DATABASEENV_H
#define DATABASEENV_H

#include "DatabaseWorkerPool.h"
#include "Define.h"

#include "Implementation/CharacterDatabase.h"
#include "Implementation/LoginDatabase.h"
#include "Implementation/WorldDatabase.h"

#include "PreparedStatement.h"
#include "QueryCallback.h"
#include "Transaction.h"

/// Accessor to the world database
AC_DATABASE_API extern DatabaseWorkerPool<WorldDatabaseConnection> WorldDatabase;
/// Accessor to the character database
AC_DATABASE_API extern DatabaseWorkerPool<CharacterDatabaseConnection> CharacterDatabase;
/// Queue of its own for the pet tables except character_pet, so a pet load does not wait
/// behind other character writes. Their writes and the pet load use it, which keeps order.
AC_DATABASE_API extern DatabaseWorkerPool<CharacterDatabaseConnection> CharacterPetDatabase;
/// Queue of its own for account_data and account_tutorial, so SMSG_AUTH_RESPONSE does not
/// wait behind bot traffic. Their writes and the session's read use it, which keeps order.
AC_DATABASE_API extern DatabaseWorkerPool<CharacterDatabaseConnection> CharacterSessionDatabase;
/// Accessor to the realm/login database
AC_DATABASE_API extern DatabaseWorkerPool<LoginDatabaseConnection> LoginDatabase;

#endif
