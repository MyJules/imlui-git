// The changes of a repository, one at a time. It also keeps what went wrong with one after the app was quit, when
// nothing shows it any more.
export module git.change_lock;

import std;

export namespace git {

/// The text the user wrote for a change, as it is said when the change is lost: "" for none.
[[nodiscard]] std::string writtenText(std::string_view text);
/// What is said of a change that wasn't made before the app was quit. `what`: "Staging"; `text`: what the user wrote
/// for it, "" for nothing.
[[nodiscard]] std::string notDoneText(std::string_view what, std::string_view text);

class ChangeLock {
public:
    /// Calls `change` once no other change is being made. One that has begun is finished, whatever happens to `stop`;
    /// one that still waits when `stop` is requested isn't made, and "Stopped" is thrown. Once that is requested nobody
    /// is told of an error, so finish() tells it.
    /// `what` is being done: "Staging". `text`: what the user has written for it, so that it isn't lost.
    template <class Change>
    auto run(const std::stop_token& stop, std::string_view what, Change change, std::string_view text = {}) {
        const std::string written = writtenText(text);
        begin(stop, notDoneText(what, text));
        const End end{*this};
        try {
            return change();
        } catch (const std::exception& error) {
            if (stop.stop_requested()) lose(error.what() + written);
            throw;
        }
    }

    /// The same for a change that the user can stop, which looks at `stop` by itself. finish() tells nothing of it.
    template <class Change>
    auto runStoppable(const std::stop_token& stop, Change change) {
        begin(stop, {});
        const End end{*this};
        return change();
    }

    /// After the app has ended: waits for the change that is being made, and for those that wait. Calls `waits` if
    /// there are any. Returns what nobody was told.
    std::string finish(const std::function<void()>& waits);

private:
    struct End {
        ChangeLock& lock;
        explicit End(ChangeLock& l) : lock{l} {}
        ~End() { lock.end(); }
        End(const End&) = delete;
        End& operator=(const End&) = delete;
    };
    /// Throws when `stop` is requested before the change can begin; `lost` is for finish() then.
    void begin(const std::stop_token& stop, std::string_view lost);
    void end();
    void lose(std::string_view what);
    /// The same with m_mutex locked.
    void addLost(std::string_view what);

    std::mutex m_mutex;
    std::condition_variable_any m_ended;
    bool m_isBusy = false;
    int m_waiting = 0;
    std::string m_lost;
};

} // namespace git

module :private;

namespace git {

std::string writtenText(std::string_view text) {
    return text.empty() ? "" : std::format("\n\nThe message was:\n\n{}", text);
}

std::string notDoneText(std::string_view what, std::string_view text) {
    return std::format("Not done before the app was quit: {}{}", what, writtenText(text));
}

void ChangeLock::begin(const std::stop_token& stop, std::string_view lost) {
    std::unique_lock lock{m_mutex};
    ++m_waiting;
    m_ended.wait(lock, stop, [&] { return !m_isBusy; });
    --m_waiting;
    if (stop.stop_requested()) {
        addLost(lost);
        m_ended.notify_all(); // finish() waits for those that wait, too
        throw std::runtime_error{"Stopped"};
    }
    m_isBusy = true;
}

void ChangeLock::end() {
    const std::scoped_lock lock{m_mutex};
    m_isBusy = false;
    m_ended.notify_all();
}

void ChangeLock::lose(std::string_view what) {
    const std::scoped_lock lock{m_mutex};
    addLost(what);
}

void ChangeLock::addLost(std::string_view what) {
    if (!m_lost.empty() && !what.empty()) m_lost += "\n\n";
    m_lost += what;
}

std::string ChangeLock::finish(const std::function<void()>& waits) {
    std::unique_lock lock{m_mutex};
    const auto isDone = [&] { return !m_isBusy && m_waiting == 0; };
    if (!isDone()) {
        lock.unlock();
        waits();
        lock.lock();
        m_ended.wait(lock, isDone);
    }
    return std::exchange(m_lost, {});
}

} // namespace git
