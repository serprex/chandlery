#include <iostream>
#include <map>
#include <string>
#include <vector>
#include <algorithm>
struct E { std::string s; ~E(){} };
int main(){ std::map<std::string,int> m{{"x",1},{"y",2}}; std::vector<int> v{3,1,2}; std::sort(v.begin(),v.end());
 for(auto&[k,n]:m) std::cout<<k<<"="<<n<<" "; for(int i:v) std::cout<<i; std::cout<<std::endl;
#ifdef __cpp_exceptions
 try { try { throw E{"thrown"}; } catch(int){ std::cout<<"no\n"; } } catch(const E&e){ std::cout<<e.s<<"\n"; }
#endif
}
