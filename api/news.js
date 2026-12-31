const {sb,json}=require('./_lib');
module.exports=async(req,res)=>{try{const rows=await sb('/rest/v1/launcher_news?select=title,body,url,image_url,created_at&order=created_at.desc&limit=10');json(res,200,{news:rows});}catch(e){json(res,500,{error:e.message});}};
