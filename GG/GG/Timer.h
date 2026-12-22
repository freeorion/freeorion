//! GiGi - A GUI for OpenGL
//!
//!  Copyright (C) 2003-2008 T. Zachary Laine <whatwasthataddress@gmail.com>
//!  Copyright (C) 2013-2020 The FreeOrion Project
//!
//! Released under the GNU Lesser General Public License 2.1 or later.
//! Some Rights Reserved.  See COPYING file or https://www.gnu.org/licenses/lgpl-2.1.txt
//! SPDX-License-Identifier: LGPL-2.1-or-later

//! @file GG/Timer.h
//!
//! Contains the Timer class, which allows Wnds to receive regular
//! notifications of the passage of time.

#ifndef _GG_Timer_h_
#define _GG_Timer_h_

#include <GG/Base.h>
#include <memory>

namespace GG {

class Wnd;

/** \brief Timer notifies a Wnd when Update is called after an interval has elapsed.

    Interval is not realtime; a notification can only occur when Update is called. */
class GG_API Timer
{
public:
    /** Takes an interval between notifications */
    explicit Timer(uint32_t interval);
    Timer(const Timer&) = delete;

    ~Timer();

    uint32_t Interval() const noexcept { return m_interval; } ///< interval in ms between notifications by the timer
    bool Running() const noexcept { return m_running; };          ///< true iff the timer is operating.  When false, this indicates that no notifications will occur until Start() is called.

    void Reset();                               ///< Resets the last-firing time of the timer to the current time.
    void SetInterval(uint32_t interval) noexcept { m_interval = interval; } ///< Sets notification interval
    void Connect(std::weak_ptr<Wnd> wnd);       ///< Connects this timer to \a wnd, meaning that \a wnd will be notified when the timer fires.
    void Start() noexcept { m_running = true; } ///< Starts the timer firing; does not reset the timer.
    void Stop() noexcept { m_running = false; } ///< Stops the timer firing until Start() is called.
    void Restart() { Reset(); Start(); }

    void Update(uint32_t ticks);                ///< Signals connected Wnd iff the timer is running and the last time it fired is is more the interval ago.

private:
    std::weak_ptr<Wnd>  m_target_wnd;
    uint32_t            m_interval = 0;
    uint32_t            m_last_fire = 0;
    bool                m_running = true;
};

}


#endif
