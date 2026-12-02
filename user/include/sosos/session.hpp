#ifndef SOSOS_SESSION_HPP
#define SOSOS_SESSION_HPP
#include "sosos/account.hpp"
namespace sosos::identity {
enum class SessionState:uint8_t { Empty=0U,Active=1U,Locked=2U,Ended=3U };
struct Session {
 uint64_t id;uint32_t account_id;uint32_t generation;uint64_t last_activity;
 SessionState state;uint8_t reserved[7];
};
inline bool begin_session(Session* session,const AccountRecord& account,
                          uint64_t session_id,bool credential_verified,uint64_t tick) noexcept {
 if(session==nullptr||session_id==0U||!credential_verified||!valid_account(account)||
    account.enabled!=1U||account.locked!=0U||
    (session->state!=SessionState::Empty&&session->state!=SessionState::Ended))return false;
 uint32_t generation=session->generation+1U;if(generation==0U)generation=1U;
 *session={session_id,account.id,generation,tick,SessionState::Active,{0U,0U,0U,0U,0U,0U,0U}};
 return true;
}
inline bool lock_session(Session* session,uint64_t tick) noexcept {
 if(session==nullptr||session->state!=SessionState::Active)return false;
 session->state=SessionState::Locked;session->last_activity=tick;return true;
}
// Credential verification is deliberately external; this state machine does
// not store passwords or implement a home-grown password hash.
inline bool unlock_session(Session* session,bool credential_verified,uint64_t tick) noexcept {
 if(session==nullptr||session->state!=SessionState::Locked||!credential_verified)return false;
 session->state=SessionState::Active;session->last_activity=tick;return true;
}
inline bool end_session(Session* session,uint64_t tick) noexcept {
 if(session==nullptr||(session->state!=SessionState::Active&&session->state!=SessionState::Locked))return false;
 session->state=SessionState::Ended;session->last_activity=tick;return true;
}
constexpr bool session_authorized(const Session& session,const AccountRecord& account,
                                  Permission permission) noexcept {
 return session.state==SessionState::Active&&session.account_id==account.id&&
        has_permission(account,permission);
}
}
#endif
