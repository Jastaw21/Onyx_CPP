//
// Created by jacks on 10/02/2026.
//

#ifndef ONYXCPP_SEARCHTHREAD_H
#define ONYXCPP_SEARCHTHREAD_H
#include <condition_variable>
#include <thread>
#include <utility>

#include "Board.h"
#include "CancellationToken.h"
#include "Searcher.h"

class SearchController;

class SearchThread {
public:

    SearchThread(Board& board, SearchController* controller,
                 std::function<void(const SearchInfo&)> callback = nullptr) : board_(board),
                                                                              searcher_(board, token_, controller,
                                                                                  std::move(callback)), options_(),
                                                                              lastResults(),
                                                                              thread(&SearchThread::loop, this),
                                                                              controller_(controller){}

    ~SearchThread(){ {
            std::lock_guard lock(mutex);
            exiting = true;
        }
        cv.notify_one();
        if (thread.joinable())
            thread.join();
    }

    void Start(const SearchOptions& options){ {
            std::lock_guard lock(mutex);
            options_ = options;
            token_.reset(); // get a new token
            searching = true;
        }
        cv.notify_one();
    }

    Searcher& GetSearcher(){ return searcher_; }

    void Stop(){
        token_.stop();
        std::unique_lock lock(mutex);
        cv.wait(lock, [this]{ return !searching; });
    }
    SearchResults getLastResults() const{ return lastResults; }

private:

    void loop();


    CancellationToken token_;
    Board& board_;
    Searcher searcher_;
    SearchOptions options_;
    SearchResults lastResults;


    std::thread thread;
    std::condition_variable cv;
    std::mutex mutex;

    bool searching = false;
    bool exiting = false;
    SearchController* controller_;
};


#endif //ONYXCPP_SEARCHTHREAD_H