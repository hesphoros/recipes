#include <algorithm>
#include <vector>
#include <stdio.h>
#include "../Mutex.h"
#include <boost/enable_shared_from_this.hpp>
#include <boost/shared_ptr.hpp>
#include <boost/weak_ptr.hpp>

class Observable;

class Observer : public boost::enable_shared_from_this<Observer>
{
 public:
  virtual ~Observer();
  virtual void update() = 0;

  void observe(Observable* s);

 protected:
  Observable* subject_;
};

class Observable
{
 public:
  void register_(boost::weak_ptr<Observer> x);
  // void unregister(boost::weak_ptr<Observer> x);

  /**
   * @brief 惰性删除( Lazy Deletion )
   * @warning 在多线程环境下,这种做法仍然不是完全安全的,而且锁颗粒度较大
   *  1. 锁争用 Lock Contention: 代码中nofityObservers()函数全程持有mutex_
   *     如果observers_ 数量过多, 或者 update()函数执行时间过长
   *     可能导致其他线程在register_时阻塞较长时间
   *  2. 死锁 Deadlock: 
   *     - 如果在用户的obj->update()函数中又调用了register 
   *       例如：某个事件触发后需要注册新的监听器），或者调
   *       用了其他也需要该锁的方法：
   *     1. 如果mutex是不可重入锁(Reentrant Lock), 则会导致死锁 (自己等待自己)
   *     2. 如果mutex是可重入锁 
   *        则程序可以再次加锁,但此时iterators 正在遍历 vector，
   *        而 register_ 可能会 push_back 导致 vector 扩容重新分配内存，
   *        这会导致 notifyObservers 中的迭代器失效（Iterator Invalidation），
   *        进而导致 Core Dump。
   */
  void notifyObservers()
  {
    muduo::MutexLockGuard lock(mutex_);
    Iterator it = observers_.begin();
    while (it != observers_.end())
    {
      boost::shared_ptr<Observer> obj(it->lock());
      if (obj)
      {
        obj->update();
        ++it;
      }
      else
      {
        printf("notifyObservers() erase\n");
        it = observers_.erase(it);
      }
    }
  }

 private:
  mutable muduo::MutexLock mutex_;

  // 使用weak_ptr的好处:
  // 1. weak_ptr不拥有对象的所有权,不会影响对象的生命周期
  // 2. 可以通过lock()方法尝试获取shared_ptr,从而判断对象是否还存活
  // 3. 避免了循环引用的问题
  std::vector<boost::weak_ptr<Observer> > observers_;
  typedef std::vector<boost::weak_ptr<Observer> >::iterator Iterator;
};

Observer::~Observer()
{
  // subject_->unregister(this);
}

void Observer::observe(Observable* s)
{
  s->register_(shared_from_this());
  subject_ = s;
}

void Observable::register_(boost::weak_ptr<Observer> x)
{
  observers_.push_back(x);
}

//void Observable::unregister(boost::weak_ptr<Observer> x)
//{
//  Iterator it = std::find(observers_.begin(), observers_.end(), x);
//  observers_.erase(it);
//}

// ---------------------

class Foo : public Observer
{
  virtual void update()
  {
    printf("Foo::update() %p\n", this);
  }
};

int main()
{
  Observable subject;
  {
    boost::shared_ptr<Foo> p(new Foo);
    p->observe(&subject);
    subject.notifyObservers();
  }
  subject.notifyObservers();
}

