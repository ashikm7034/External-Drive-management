#pragma once
using Paths=std::vector<S>;
Paths clip;
std::vector<bool> marks;
int anchor=-1,marked=0;
void clearSelection(){
 marks.clear();marked=0;anchor=sel=-1;
}
bool selected(int n){
 return n>=0 && n<int(marks.size()) && marks[n];
}
void selectRow(int n,bool toggle=false,bool extend=false){
 if(n<0||n>=int(view.size()))return;
 if(marks.size()!=view.size())marks.assign(view.size(),false);
 if(!toggle){
  if(marked==1 && sel>=0)marks[sel]=false;
  else if(marked)std::fill(marks.begin(),marks.end(),false);
  marked=0;
 }
 if(extend&&anchor>=0){
  for(int i=std::min(anchor,n);i<=std::max(anchor,n);i++)
   if(!marks[i]){marks[i]=true;++marked;}
 }else{
  anchor=n;marks[n]=!marks[n];marked+=marks[n]?1:-1;
 }
 sel=selected(n)?n:int(std::find(marks.begin(),marks.end(),true)-marks.begin());
 if(!marked)sel=-1;
}
void selectGroup(bool invert){
 if(invert){marks.resize(view.size(),false);marks.flip();marked=int(view.size())-marked;}
 else{marks.assign(view.size(),true);marked=int(view.size());}
 anchor=sel=marked?int(std::find(marks.begin(),marks.end(),true)-marks.begin()):-1;
}
Paths selection(){
 Paths result;
 for(int i=0;i<int(view.size());++i)if(selected(i))result.push_back(join(path,files[view[i]].name));
 return result;
}
S shellList(const Paths& paths){
 S result;
 for(const auto& item:paths){result+=item;result.push_back(0);}
 return result; // c_str() supplies the second trailing NUL.
}
S describe(const Paths& paths){
 if(paths.size()==1)return paths.front();
 S result=to_wstring(paths.size())+L" selected items";
 for(size_t i=0;i<std::min<size_t>(paths.size(),5);i++)result+=L"\n"+paths[i];
 if(paths.size()>5)result+=L"\n…";
 return result;
}
