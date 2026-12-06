#include "sosos/session.hpp"
#include <cstdlib>
#include <iostream>
int main(){using namespace sosos::identity;
 AccountRecord user{42U,Role::Standard,1U,0U,0U,default_permissions(Role::Standard),
  {'a','b','o','l','f','a','z','l',0}};
 if(!valid_account(user))return 1;
 if(!has_permission(user,Permission::ReadFiles)||!has_permission(user,Permission::WriteFiles)||
    has_permission(user,Permission::ManageUsers))return 2;
 if(find_by_id(&user,1U,42U)!=&user||find_by_username(&user,1U,"abol faz")!=nullptr||
    find_by_username(&user,1U,"abolfazl")!=&user)return 3;
 AccountRecord uppercase{43U,Role::Administrator,1U,0U,0U,
  default_permissions(Role::Administrator),{'S','O','S','O','S','U','S','R',0}};
 if(!valid_account(uppercase)||!valid_username("SOSOSUSR")||
    find_by_username(&uppercase,1U,"SOSOSUSR")!=&uppercase)return 4;
 AccountRecord invalid=user;invalid.permissions|=(1U<<20U);if(valid_account(invalid))return 5;
 user.locked=1U;if(has_permission(user,Permission::ReadFiles))return 6;user.locked=0U;
 Session session{};
 if(begin_session(&session,user,9001U,false,10U))return 7;
 if(!begin_session(&session,user,9001U,true,10U)||!session_authorized(session,user,Permission::ReadFiles))return 8;
 if(!lock_session(&session,20U)||session_authorized(session,user,Permission::ReadFiles))return 9;
 if(unlock_session(&session,false,30U)||session.state!=SessionState::Locked)return 10;
 if(!unlock_session(&session,true,40U)||!session_authorized(session,user,Permission::ReadFiles))return 11;
 if(!end_session(&session,50U)||session_authorized(session,user,Permission::ReadFiles))return 12;
 if(begin_session(&session,user,9002U,true,60U)==false||session.generation!=2U)return 13;
 AccountRecord administrator{7U,Role::Administrator,1U,0U,0U,
  default_permissions(Role::Administrator),{'a','d','m','i','n',0}};
 Session admin_session{};
 if(!begin_session(&admin_session,administrator,7001U,true,70U)||
    !session_authorized(admin_session,administrator,Permission::ManageUsers))return 14;
 if(!session_authorized(session, user, Permission::ReadFiles)||
    session_authorized(session,user,Permission::ManageUsers))return 15;
 if(!lock_session(&admin_session,80U)||
    session_authorized(admin_session,administrator,Permission::ManageUsers))return 16;
 std::cout<<"PASS: account policy, uppercase usernames, administrator authorization, and session lifecycle\n";return EXIT_SUCCESS;}
