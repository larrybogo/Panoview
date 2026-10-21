#pragma once
#include <QImage>
#include <opencv2/opencv.hpp>

class Inpainter {
public:
    static cv::Mat qimageToMat(const QImage &img) {
        cv::Mat mat(img.height(), img.width(), CV_8UC4, (void*)img.constBits(), img.bytesPerLine());
        cv::cvtColor(mat, mat, cv::COLOR_RGBA2RGB);
        return mat.clone();
    }

    static QImage matToQImage(const cv::Mat &mat) {
        cv::Mat rgba;
        cv::cvtColor(mat, rgba, cv::COLOR_RGB2RGBA);
        return QImage((const uchar*)rgba.data, rgba.cols, rgba.rows, rgba.step, QImage::Format_RGBA8888).copy();
    }

    static cv::Mat inpaint(const cv::Mat &src, const cv::Mat &mask) {
        cv::Mat dst;
        cv::inpaint(src, mask, dst, 3.0, cv::INPAINT_TELEA);
        return dst;
    }
};
