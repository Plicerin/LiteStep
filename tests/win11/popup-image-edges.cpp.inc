void Brush::ComputeEdgeData(D2D1_SIZE_F size, WindowData *data) {
  // Source edges stay fixed; only the center stretches to the destination.
  float left = imageEdges.left, right = imageEdges.right;
  float top = imageEdges.top, bottom = imageEdges.bottom;
  if (left + right > size.width) {float k=size.width/(left+right);left*=k;right*=k;}
  if (top + bottom > size.height) {float k=size.height/(top+bottom);top*=k;bottom*=k;}
  float width=data->position.right-data->position.left, height=data->position.bottom-data->position.top;
  float xscale=left+right>width?width/(left+right):1.0f;
  float yscale=top+bottom>height?height/(top+bottom):1.0f;
  float sx[]={0,left,size.width-right,size.width};
  float sy[]={0,top,size.height-bottom,size.height};
  float dx[]={data->position.left,data->position.left+left*xscale,data->position.right-right*xscale,data->position.right};
  float dy[]={data->position.top,data->position.top+top*yscale,data->position.bottom-bottom*yscale,data->position.bottom};
  for(int y=0;y<3;++y)for(int x=0;x<3;++x){
    auto edge=static_cast<EdgeType>(y*3+x);
    data->imageEdgeRects[edge]=D2D1::RectF(dx[x],dy[y],dx[x+1],dy[y+1]);
    float ax=sx[x+1]>sx[x]?(dx[x+1]-dx[x])/(sx[x+1]-sx[x]):1.0f;
    float ay=sy[y+1]>sy[y]?(dy[y+1]-dy[y])/(sy[y+1]-sy[y]):1.0f;
    data->imageEdgeTransforms[edge]=D2D1::Matrix3x2F(ax,0,0,ay,dx[x]-sx[x]*ax,dy[y]-sy[y]*ay);
  }
}
