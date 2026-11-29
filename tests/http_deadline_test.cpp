#include "../components/fritzbox_aha/http_deadline.h"
#include <cassert>
#include <unistd.h>
#include <iostream>
using esphome::fritzbox_aha::HttpDeadline;
int main() {
 int sockets[2];assert(socketpair(AF_UNIX,SOCK_STREAM,0,sockets)==0);
 HttpDeadline deadline;assert(deadline.start(sockets[0],20000));
 char byte;
 auto start=std::chrono::steady_clock::now();
 assert(recv(sockets[0],&byte,1,0)==0);
 deadline.stop();
 assert(deadline.expired());
 assert(std::chrono::steady_clock::now()-start < std::chrono::seconds(1));
 close(sockets[0]);close(sockets[1]);
 assert(socketpair(AF_UNIX,SOCK_STREAM,0,sockets)==0);
 {
  HttpDeadline cancelled;assert(cancelled.start(sockets[0],20000));cancelled.stop();
  std::this_thread::sleep_for(std::chrono::milliseconds(30));
  assert(!cancelled.expired());
  assert(send(sockets[1],"x",1,0)==1 && recv(sockets[0],&byte,1,0)==1);
 }
 close(sockets[0]);close(sockets[1]);
 std::cout<<"PASS: HTTP deadline interrupts blocked read, stop joins callback, cancelled timer preserves socket\n";
}
