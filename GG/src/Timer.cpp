//! GiGi - A GUI for OpenGL
//!
//!  Copyright (C) 2006, 2008-2009 T. Zachary Laine <whatwasthataddress@gmail.com>
//!  Copyright (C) 2013-2020 The FreeOrion Project
//!
//! Released under the GNU Lesser General Public License 2.1 or later.
//! Some Rights Reserved.  See COPYING file or https://www.gnu.org/licenses/lgpl-2.1.txt
//! SPDX-License-Identifier: LGPL-2.1-or-later

#include <map>
#include <GG/GUI.h>
#include <GG/Timer.h>
#include <GG/Wnd.h>


using namespace GG;

namespace {
    unsigned int Now() {
        if (const auto gui = GUI::GetGUI())
            return gui->Ticks();
        return 0;
    }
}

Timer::Timer(uint32_t interval) :
    m_interval(interval),
    m_last_fire(Now())
{
    if (auto gui = GUI::GetGUI())
        gui->RegisterTimer(*this);
}

Timer::~Timer()
{
    if (auto gui = GUI::GetGUI())
        gui->RemoveTimer(*this);
}

void Timer::Reset()
{ m_last_fire = Now(); }

void Timer::Connect(std::weak_ptr<Wnd> wnd)
{ m_target_wnd = std::move(wnd); }

namespace {
    static_assert([]() {
        static constexpr uint32_t last{uint32_t{0xFFFFFFFF} - uint32_t{500u}};
        static constexpr uint32_t tick{100};
        static constexpr uint32_t diff = tick - last;
        return diff == 601u; // tick vs. interval rollover OK
    }());
}

void Timer::Update(uint32_t ticks)
{
    if (!m_running)
        return;

    // If ticks rolls past 0,interval should still work due to unsigned overflow
    const auto since_last_fire = ticks - m_last_fire;
    if (since_last_fire < m_interval)
        return;

    m_last_fire = ticks;

    if (auto shared_wnd = m_target_wnd.lock())
        shared_wnd->TimerFiring(ticks, this);
}
